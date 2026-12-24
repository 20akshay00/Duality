#include "duality/nodes/io/scene_loader.h"

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/nodes/io/scene_format.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/3d/standard_material_3d.h"
#include "duality/render/text/font.h"
#include "duality/render/textures/texture.h"

#include <bit>
#include <cstring>

// --- The list of scenes --------------------------------------------------------------

namespace scenes {

namespace {
constinit const Registrar *head = nullptr;
}

Registrar::Registrar(const SceneData &s) : scene(&s), next(head) { head = this; }

const Registrar *first() { return head; }

const SceneData *find(const char *name)
{
    for (const Registrar *r = head; r; r = r->next)
        if (std::strcmp(r->scene->name, name) == 0)
            return r->scene;
    return nullptr;
}

const SceneData *find(uint32_t id)
{
    for (const Registrar *r = head; r; r = r->next)
        if (core::hashName(r->scene->name) == id)
            return r->scene;
    return nullptr;
}

} // namespace scenes

// --- Loading -------------------------------------------------------------------------

namespace {

// Reads little-endian integers (the DS and the PC are little-endian) with memcpy:
// fields can sit at any address (scene_format.h), and the ARM9 misreads unaligned
// 32-bit loads through a pointer. Every read is bounds-checked against the scene's size.
static_assert(std::endian::native == std::endian::little, "scene files are little-endian");

class Reader
{
public:
    explicit Reader(const SceneData &scene) : scene_(scene) {}

    uint8_t u8() { return read<uint8_t>(); }
    uint16_t u16() { return read<uint16_t>(); }
    uint32_t u32() { return read<uint32_t>(); }
    int32_t i32() { return read<int32_t>(); }
    void skip(uint32_t n)
    {
        need(n);
        pos_ += n;
    }
    uint32_t pos() const { return pos_; }
    void seek(uint32_t pos) { pos_ = pos; }

private:
    template <class V>
    V read()
    {
        need(sizeof(V));
        V v;
        std::memcpy(&v, scene_.bytes + pos_, sizeof v);
        pos_ += sizeof v;
        return v;
    }
    void need(uint32_t n)
    {
        DL_ASSERT(pos_ + n <= scene_.size, "scene '%s': data ends early at byte %lu (truncated?)",
                  scene_.name, (unsigned long)pos_);
    }

    const SceneData &scene_;
    uint32_t pos_ = 0;
};

struct SceneHeader
{
    int count;
    const char *strings;
    uint32_t stringBytes;
    uint32_t recordsStart;
};

SceneHeader readHeader(Reader &r, const SceneData &scene)
{
    char magic[4];
    for (char &c : magic)
        c = char(r.u8());
    DL_ASSERT(std::memcmp(magic, scene_format::MAGIC, 4) == 0, "scene '%s': not a duality scene", scene.name);
    uint16_t version = r.u16();
    DL_ASSERT(version == scene_format::VERSION, "scene '%s': format version %u, expected %u (rebuild it)",
              scene.name, unsigned(version), unsigned(scene_format::VERSION));

    SceneHeader h;
    h.count = r.u16();
    h.stringBytes = r.u32();
    r.skip(4 + 20 + 12); // layout, screen, reserved, the screen plan, the recipe: sceneSettings()
    DL_ASSERT(h.count > 0, "scene '%s': has no nodes", scene.name);
    h.strings = reinterpret_cast<const char *>(scene.bytes + r.pos());
    r.skip(h.stringBytes);
    DL_ASSERT(h.stringBytes > 0 && h.strings[h.stringBytes - 1] == '\0',
              "scene '%s': string table isn't terminated", scene.name);
    h.recordsStart = r.pos();
    return h;
}

struct NodeRecord
{
    const TypeInfo *type;
    int parent;
    const char *name;
    int propCount;
};

// Reads one record's fixed part, checking everything that can be checked.
NodeRecord readRecord(Reader &r, const SceneData &scene, const SceneHeader &h, int index)
{
    uint32_t typeId = r.u32();
    int parent = int16_t(r.u16());
    uint16_t nameOffset = r.u16();
    DL_ASSERT(nameOffset < h.stringBytes, "scene '%s': node #%d: bad name offset", scene.name, index);

    NodeRecord rec{registry::find(typeId), parent, h.strings + nameOffset, r.u8()};
    DL_ASSERT(rec.type, "scene '%s': node '%s': unknown type ID %08lx (a type that isn't registered "
              "in this build?)", scene.name, rec.name, (unsigned long)typeId);
    DL_ASSERT(rec.type->construct, "scene '%s': node '%s': type %s can't be constructed by the loader",
              scene.name, rec.name, rec.type->name);
    if (index == 0)
        DL_ASSERT(parent == -1, "scene '%s': the first node ('%s') must be the root", scene.name, rec.name);
    else
        DL_ASSERT(parent >= 0 && parent < index, "scene '%s': node '%s': parent #%d must come before it",
                  scene.name, rec.name, parent);
    return rec;
}

// Reads one property header and checks it against the registry; leaves the
// reader at the start of the value, whose size (in bytes) goes to `size`.
const Property &readPropertyHeader(Reader &r, const SceneData &scene, const NodeRecord &rec, int &size)
{
    uint32_t id = r.u32();
    size = r.u8();
    const Property *p = rec.type->findProperty(id);
    DL_ASSERT(p, "scene '%s': node '%s': %s has no property with ID %08lx", scene.name, rec.name,
              rec.type->name, (unsigned long)id);
    const int expected = scene_format::valueSize(p->type); // -1: variable (PointList, Point3List)
    DL_ASSERT(scene_format::sizeFits(p->type, size), "scene '%s': node '%s': property '%s' is %d bytes, "
              "expected %s%d for %s", scene.name, rec.name, p->name, size,
              expected < 0 ? (p->type == PropType::Point3List ? "1 + 12n, n up to " : "1 + 8n, n up to ") : "",
              expected < 0 ? (p->type == PropType::Point3List ? MAX_PROPERTY_POINTS_3D : MAX_PROPERTY_POINTS) : expected,
              propTypeName(p->type));
    return *p;
}

// Pass 1: check a value without using it.
void checkValue(Reader &r, const SceneData &scene, const SceneHeader &h, const NodeRecord &rec, const Property &p,
                int size)
{
    switch (p.type)
    {
    case PropType::PointList:
    {
        const int count = r.u8();
        DL_ASSERT(size == 1 + 8 * count, "scene '%s': node '%s': '%s' says %d points in %d bytes", scene.name,
                  rec.name, p.name, count, size);
        r.skip(uint32_t(8 * count));
        break;
    }
    case PropType::Point3List:
    {
        const int count = r.u8();
        DL_ASSERT(size == 1 + 12 * count, "scene '%s': node '%s': '%s' says %d points in %d bytes", scene.name,
                  rec.name, p.name, count, size);
        r.skip(uint32_t(12 * count));
        break;
    }
    case PropType::Enum:
    {
        int32_t v = r.i32();
        DL_ASSERT(p.enumInfo->find(v), "scene '%s': node '%s': %d is not a %s", scene.name, rec.name,
                  int(v), p.enumInfo->name);
        break;
    }
    case PropType::Texture:
    {
        uint32_t id = r.u32();
        DL_ASSERT(Texture::find(id), "scene '%s': node '%s': unknown texture ID %08lx", scene.name,
                  rec.name, (unsigned long)id);
        break;
    }
    case PropType::NodePath:
    case PropType::String:
        DL_ASSERT(r.u16() < h.stringBytes, "scene '%s': node '%s': bad string offset", scene.name, rec.name);
        break;
    case PropType::Font:
    {
        uint32_t id = r.u32();
        DL_ASSERT(Font::find(id), "scene '%s': node '%s': unknown font ID %08lx", scene.name, rec.name,
                  (unsigned long)id);
        break;
    }
    case PropType::Sound:
    {
        uint32_t id = r.u32();
        DL_ASSERT(audio::find(id), "scene '%s': node '%s': unknown sound ID %08lx (sounds are files under sounds/)",
                  scene.name, rec.name, (unsigned long)id);
        break;
    }
    case PropType::TileMap:
    {
        uint32_t id = r.u32();
        DL_ASSERT(TileMapData::find(id), "scene '%s': node '%s': unknown tile map ID %08lx (maps are under maps/)",
                  scene.name, rec.name, (unsigned long)id);
        break;
    }
    case PropType::Mesh:
    {
        uint32_t id = r.u32();
        DL_ASSERT(Mesh::find(id), "scene '%s': node '%s': unknown mesh ID %08lx", scene.name, rec.name,
                  (unsigned long)id);
        break;
    }
    case PropType::CollisionMesh:
    {
        uint32_t id = r.u32();
        DL_ASSERT(CollisionMesh::find(id), "scene '%s': node '%s': unknown collision mesh ID %08lx", scene.name,
                  rec.name, (unsigned long)id);
        break;
    }
    case PropType::Material:
    {
        uint32_t id = r.u32();
        DL_ASSERT(StandardMaterial3D::find(id),
                  "scene '%s': node '%s': unknown material ID %08lx (materials are materials/NAME.material.json)",
                  scene.name, rec.name, (unsigned long)id);
        break;
    }
    case PropType::Scene:
    {
        uint32_t id = r.u32();
        DL_ASSERT(scenes::find(id), "scene '%s': node '%s': property '%s' names a scene that isn't in this "
                  "build (ID %08lx)", scene.name, rec.name, p.name, (unsigned long)id);
        break;
    }
    default:
        r.skip(uint32_t(scene_format::valueSize(p.type)));
        break;
    }
}

// Pass 2: decode a value into the property's C++ type and set it.
void setValue(Reader &r, const SceneHeader &h, Node &node, const Property &p)
{
    switch (p.type)
    {
    case PropType::Int:
    case PropType::Angle:
    case PropType::Enum:
    {
        int32_t v = r.i32();
        p.set(node, &v);
        break;
    }
    case PropType::Bool:
    {
        bool v = r.u8() != 0;
        p.set(node, &v);
        break;
    }
    case PropType::Fx12:
    {
        fx12 v = fx12::fromRaw(r.i32());
        p.set(node, &v);
        break;
    }
    case PropType::Vector2:
    {
        Vector2 v;
        v.x = fx12::fromRaw(r.i32());
        v.y = fx12::fromRaw(r.i32());
        p.set(node, &v);
        break;
    }
    case PropType::Texture:
    {
        Texture *v = Texture::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::NodePath:
    case PropType::String:
    {
        const char *v = h.strings + r.u16();
        p.set(node, &v);
        break;
    }
    case PropType::Color:
    {
        const uint16_t rgb = r.u16();
        const uint8_t alpha = r.u8();
        const uint16_t boost = rgb & 0x8000 ? r.u16() : 0; // overbright
        Color v(uint16_t(rgb & 0x7FFF), alpha, boost);
        p.set(node, &v);
        break;
    }
    case PropType::Font:
    {
        const Font *v = Font::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::Sound:
    {
        const SoundEntry *v = audio::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::TileMap:
    {
        const TileMapData *v = TileMapData::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::Scene:
    {
        const SceneData *v = scenes::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::Vector3:
    {
        Vector3 v;
        v.x = fx12::fromRaw(r.i32());
        v.y = fx12::fromRaw(r.i32());
        v.z = fx12::fromRaw(r.i32());
        p.set(node, &v);
        break;
    }
    case PropType::EulerAngles:
    {
        EulerAngles v;
        v.x = r.u16() & 0x7FFF;
        v.y = r.u16() & 0x7FFF;
        v.z = r.u16() & 0x7FFF;
        p.set(node, &v);
        break;
    }
    case PropType::Mesh:
    {
        const Mesh *v = Mesh::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::CollisionMesh:
    {
        const CollisionMesh *v = CollisionMesh::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::Material:
    {
        StandardMaterial3D *v = StandardMaterial3D::find(r.u32());
        p.set(node, &v);
        break;
    }
    case PropType::PointList:
    {
        Vector2 points[MAX_PROPERTY_POINTS]; // the setter copies them
        const int count = r.u8();
        for (int i = 0; i < count; i++)
        {
            points[i].x = fx12::fromRaw(r.i32());
            points[i].y = fx12::fromRaw(r.i32());
        }
        const PointList v{points, count};
        p.set(node, &v);
        break;
    }
    case PropType::Point3List:
    {
        Vector3 points[MAX_PROPERTY_POINTS_3D]; // the setter copies them
        const int count = r.u8();
        for (int i = 0; i < count; i++)
        {
            points[i].x = fx12::fromRaw(r.i32());
            points[i].y = fx12::fromRaw(r.i32());
            points[i].z = fx12::fromRaw(r.i32());
        }
        const Point3List v{points, count};
        p.set(node, &v);
        break;
    }
    }
}

} // namespace

namespace {

// The type of node record `index` (pass 1 keeps no table, so it walks the
// records again; scenes are small, and pools check only once).
const TypeInfo *typeAt(const SceneData &scene, const SceneHeader &h, int index)
{
    Reader r(scene);
    r.seek(h.recordsStart);
    for (int i = 0;; i++)
    {
        NodeRecord rec = readRecord(r, scene, h, i);
        if (i == index)
            return rec.type;
        for (int k = 0; k < rec.propCount; k++)
        {
            int size;
            readPropertyHeader(r, scene, rec, size);
            r.skip(uint32_t(size));
        }
    }
}

struct ConnectionRecord
{
    int from, to;
    const SignalInfo *signal;
    const MethodInfo *method;
};

ConnectionRecord readConnection(Reader &r, const SceneData &scene, const SceneHeader &h)
{
    ConnectionRecord c;
    c.from = r.u16();
    uint32_t signalId = r.u32();
    c.to = r.u16();
    uint32_t methodId = r.u32();
    DL_ASSERT(c.from < h.count && c.to < h.count, "scene '%s': a connection names node #%d, but there are %d",
              scene.name, c.from < h.count ? c.to : c.from, h.count);
    const TypeInfo *fromType = typeAt(scene, h, c.from), *toType = typeAt(scene, h, c.to);
    c.signal = fromType->findSignal(signalId);
    c.method = toType->findMethod(methodId);
    DL_ASSERT(c.signal, "scene '%s': connection from node #%d: %s has no signal with ID %08lx", scene.name,
              c.from, fromType->name, (unsigned long)signalId);
    DL_ASSERT(c.method, "scene '%s': connection to node #%d: %s has no method with ID %08lx", scene.name,
              c.to, toType->name, (unsigned long)methodId);
    DL_ASSERT(c.signal->signature == c.method->signature,
              "scene '%s': signal %s.%s and method %s.%s take different arguments", scene.name,
              fromType->name, c.signal->name, toType->name, c.method->name);
    return c;
}

} // namespace

SceneSettings sceneSettings(const SceneData &scene)
{
    DL_ASSERT(scene.size >= uint32_t(scene_format::HEADER_SIZE) &&
                  std::memcmp(scene.bytes, scene_format::MAGIC, 4) == 0,
              "scene '%s': not a duality scene", scene.name);
    SceneSettings s;
    s.layout = scene.bytes[scene_format::LAYOUT_OFFSET] == 1 ? SceneLayout::Single : SceneLayout::Dual;
    s.screen = scene.bytes[scene_format::SCREEN_OFFSET] == 1 ? Screen::Bottom : Screen::Top;
    const uint8_t *plan = scene.bytes + scene_format::PLAN_OFFSET;
    for (int bg = 0; bg < BG_COUNT; bg++)
    {
        s.plan.roles[bg] = LayerRole(plan[bg]);
        std::memcpy(&s.plan.names[bg], plan + 4 + bg * 4, 4); // little-endian, as the DS and the PC are
    }
    const uint8_t *recipe = scene.bytes + scene_format::RECIPE_OFFSET;
    for (int b = 0; b < VRAM_BANK_COUNT; b++)
        s.recipe.banks[b] = BankSetting{BankUse(recipe[b] & 15), uint8_t(recipe[b] >> 4)};
    return s;
}

SceneInfo checkScene(const SceneData &scene)
{
    Reader r(scene);
    SceneHeader h = readHeader(r, scene);

    // Worst case per node: its size plus alignment padding. Plus the pointer list.
    SceneInfo info;
    info.nodeCount = h.count;
    info.memory = sizeof(Node *) * size_t(h.count) + alignof(Node *);
    for (int i = 0; i < h.count; i++)
    {
        NodeRecord rec = readRecord(r, scene, h, i);
        if (i == 0)
            info.rootType = rec.type;
        info.memory += rec.type->size + rec.type->align - 1;
        for (int k = 0; k < rec.propCount; k++)
        {
            int size;
            const Property &p = readPropertyHeader(r, scene, rec, size);
            checkValue(r, scene, h, rec, p, size);
        }
    }
    info.connectionCount = r.u16();
    for (int i = 0; i < info.connectionCount; i++)
        readConnection(r, scene, h);
    int groups = r.u16();
    for (int i = 0; i < groups; i++)
    {
        int node = r.u16();
        r.u32();
        DL_ASSERT(node < h.count, "scene '%s': a group names node #%d, but there are %d", scene.name, node,
                  h.count);
    }
    DL_ASSERT(r.pos() == scene.size, "scene '%s': %lu unexpected bytes after the last node", scene.name,
              (unsigned long)(scene.size - r.pos()));
    return info;
}

namespace {

// Pass 1's memory figure. A registered scene (DL_SCENE, or a file the PC host converted) is checked at
// its first load only, since its bytes never change. The PC host's reload
// gives a scene new bytes and keeps the old ones alive (scene_files.cpp), so an address is never
// reused for other contents. A scene outside the list (a test's, the editor's preview) is checked
// every time.
size_t checkedMemory(const SceneData &scene)
{
    for (const scenes::Registrar *r = scenes::first(); r; r = r->next)
        if (r->scene == &scene)
        {
            if (r->checkedBytes != scene.bytes)
            {
                r->checkedMemory = uint32_t(checkScene(scene).memory); // panics on bad data: nothing kept
                r->checkedBytes = scene.bytes;
            }
            return r->checkedMemory;
        }
    return checkScene(scene).memory;
}

} // namespace

LoadedScene loadScene(const SceneData &scene, BumpAllocator &memory, const SceneInfo *checked)
{
    // --- 1. Check everything and add up the memory (once per registered scene) -----
    size_t need = checked ? checked->memory : checkedMemory(scene);
    size_t available = memory.available(); // less what the other screen's scene uses (shareBlock)
    DL_ASSERT(need <= available, "scene '%s': needs %lu bytes of %s memory, only %lu of %lu free",
              scene.name, (unsigned long)need, memory.name(), (unsigned long)available,
              (unsigned long)memory.capacity());

    // --- 2. Build ----------------------------------------------------------------------
    Reader r(scene);
    SceneHeader h = readHeader(r, scene);
    LoadedScene loaded;
    loaded.scene = &scene;
    loaded.nodes = memory.allocArray<Node *>(size_t(h.count));
    r.seek(h.recordsStart);
    for (int i = 0; i < h.count; i++)
    {
        NodeRecord rec = readRecord(r, scene, h, i);
        Node *node = rec.type->construct(memory.alloc(rec.type->size, rec.type->align));
        loaded.nodes[i] = node;
        loaded.count = i + 1;
        node->setName(rec.name);
        for (int k = 0; k < rec.propCount; k++)
        {
            int size;
            setValue(r, h, *node, readPropertyHeader(r, scene, rec, size));
        }
        if (rec.parent >= 0)
            loaded.nodes[rec.parent]->addChild(*node);
    }
    loaded.root = loaded.nodes[0];

    // --- 3. Resolve NodeRefs (own and inherited NodePath properties) -----------------
    for (int i = 0; i < loaded.count; i++)
        for (const TypeInfo *t = &loaded.nodes[i]->type(); t; t = t->base)
            for (int k = 0; k < t->propertyCount; k++)
                if (t->properties[k].resolve)
                    t->properties[k].resolve(*loaded.nodes[i]);

    // --- ... and connect signals (checked in pass 1; the lookups are repeated here,
    // by the node objects' types, which avoids walking the records again) -----------
    int connections = r.u16();
    for (int i = 0; i < connections; i++)
    {
        int from = r.u16();
        uint32_t signalId = r.u32();
        int to = r.u16();
        uint32_t methodId = r.u32();
        Node &source = *loaded.nodes[from], &target = *loaded.nodes[to];
        const SignalInfo *signal = source.type().findSignal(signalId);
        const MethodInfo *method = target.type().findMethod(methodId);
        method->connect(signal->get(source), target);
    }

    // --- ... and put nodes in their groups (before they enter the tree: ready() can find them) ---
    int groups = r.u16();
    for (int i = 0; i < groups; i++)
    {
        int node = r.u16();
        loaded.nodes[node]->addToGroup(r.u32());
    }

    return loaded;
}

void destroyScene(const LoadedScene &loaded)
{
    // Reverse order: children (later in the file) before their parents.
    for (int i = loaded.count - 1; i >= 0; i--)
        loaded.nodes[i]->~Node(); // virtual: runs the most derived destructor
}

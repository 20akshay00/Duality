#include "duality/asset_pipeline/scenes/scene_writer.h"

#include "duality/core/assert.h"
#include "duality/core/hash.h"
#include "duality/nodes/io/scene_format.h"

namespace {

void put8(std::vector<uint8_t> &out, uint32_t v) { out.push_back(uint8_t(v)); }
void put16(std::vector<uint8_t> &out, uint32_t v)
{
    put8(out, v);
    put8(out, v >> 8);
}
void put32(std::vector<uint8_t> &out, uint32_t v)
{
    put16(out, v);
    put16(out, v >> 16);
}

std::vector<uint8_t> le32(int32_t v)
{
    std::vector<uint8_t> out;
    put32(out, uint32_t(v));
    return out;
}

} // namespace

uint32_t SceneWriter::addString(const char *text)
{
    uint32_t offset = uint32_t(strings_.size());
    strings_ += text;
    strings_ += '\0';
    DL_ASSERT(strings_.size() <= 0xFFFF, "SceneWriter: more than 64 KB of names and paths");
    return offset;
}

int SceneWriter::addNode(const char *type, const char *name, int parent)
{
    int index = int(nodes_.size());
    DL_ASSERT(index < 0x7FFF, "SceneWriter: too many nodes");
    DL_ASSERT(index == 0 ? parent == -1 : (parent >= 0 && parent < index),
              "SceneWriter: node '%s': the first node is the root; others need an earlier parent", name);
    nodes_.push_back({core::hashName(type), parent, addString(name), {}});
    return index;
}

void SceneWriter::add(int node, const char *property, std::vector<uint8_t> value)
{
    setRaw(node, core::hashName(property), std::move(value));
}

void SceneWriter::setRaw(int node, uint32_t propertyId, std::vector<uint8_t> value)
{
    DL_ASSERT(node >= 0 && node < int(nodes_.size()), "SceneWriter: no node #%d", node);
    nodes_[size_t(node)].props.push_back({propertyId, std::move(value)});
}

void SceneWriter::setInt(int node, const char *p, int32_t v) { add(node, p, le32(v)); }
void SceneWriter::setBool(int node, const char *p, bool v) { add(node, p, {uint8_t(v ? 1 : 0)}); }
void SceneWriter::setFx12(int node, const char *p, fx12 v) { add(node, p, le32(v.raw())); }
void SceneWriter::setAngle(int node, const char *p, int32_t a) { add(node, p, le32(a)); }
void SceneWriter::setEnum(int node, const char *p, int32_t v) { add(node, p, le32(v)); }

void SceneWriter::setVec2(int node, const char *p, Vector2 v)
{
    std::vector<uint8_t> out = le32(v.x.raw());
    put32(out, uint32_t(v.y.raw()));
    add(node, p, out);
}

void SceneWriter::setPoints(int node, const char *p, const std::vector<Vector2> &points)
{
    DL_ASSERT(points.size() <= size_t(MAX_PROPERTY_POINTS), "SceneWriter: %d points (at most %d)",
              int(points.size()), MAX_PROPERTY_POINTS);
    std::vector<uint8_t> out{uint8_t(points.size())};
    for (const Vector2 &v : points)
    {
        put32(out, uint32_t(v.x.raw()));
        put32(out, uint32_t(v.y.raw()));
    }
    add(node, p, out);
}

void SceneWriter::setPoints3(int node, const char *p, const std::vector<Vector3> &points)
{
    DL_ASSERT(points.size() <= size_t(MAX_PROPERTY_POINTS_3D), "SceneWriter: %d 3D points (at most %d)",
              int(points.size()), MAX_PROPERTY_POINTS_3D);
    std::vector<uint8_t> out{uint8_t(points.size())};
    for (const Vector3 &v : points)
    {
        put32(out, uint32_t(v.x.raw()));
        put32(out, uint32_t(v.y.raw()));
        put32(out, uint32_t(v.z.raw()));
    }
    add(node, p, out);
}

void SceneWriter::setTexture(int node, const char *p, const char *textureName)
{
    add(node, p, le32(int32_t(core::hashName(textureName))));
}

void SceneWriter::connect(int from, const char *signal, int to, const char *method)
{
    connections_.push_back({from, core::hashName(signal), to, core::hashName(method)});
}

void SceneWriter::addToGroup(int node, const char *group) { groups_.push_back({node, core::hashName(group)}); }

void SceneWriter::setScene(int node, const char *p, const char *sceneName)
{
    add(node, p, le32(int32_t(core::hashName(sceneName))));
}

void SceneWriter::setString(int node, const char *p, const char *text)
{
    std::vector<uint8_t> out;
    put16(out, addString(text));
    add(node, p, out);
}

void SceneWriter::setColor(int node, const char *p, Color color)
{
    std::vector<uint8_t> out;
    put16(out, uint16_t((color.value & 0x7FFF) | (color.boost ? 0x8000 : 0)));
    out.push_back(color.alpha);
    if (color.boost)
        put16(out, color.boost);
    add(node, p, out);
}

void SceneWriter::setFont(int node, const char *p, const char *fontName)
{
    add(node, p, le32(int32_t(core::hashName(fontName))));
}

void SceneWriter::setSound(int node, const char *p, const char *soundName)
{
    add(node, p, le32(int32_t(core::hashName(soundName))));
}

void SceneWriter::setVec3(int node, const char *p, Vector3 v)
{
    std::vector<uint8_t> out = le32(v.x.raw());
    put32(out, uint32_t(v.y.raw()));
    put32(out, uint32_t(v.z.raw()));
    add(node, p, out);
}

void SceneWriter::setEuler(int node, const char *p, EulerAngles a)
{
    std::vector<uint8_t> out;
    put16(out, uint16_t(a.x & 0x7FFF));
    put16(out, uint16_t(a.y & 0x7FFF));
    put16(out, uint16_t(a.z & 0x7FFF));
    add(node, p, out);
}

void SceneWriter::setMesh(int node, const char *p, const char *meshName)
{
    add(node, p, le32(int32_t(core::hashName(meshName))));
}

void SceneWriter::setTileMap(int node, const char *p, const char *mapName)
{
    add(node, p, le32(int32_t(core::hashName(mapName))));
}

void SceneWriter::setNodePath(int node, const char *p, const char *path)
{
    std::vector<uint8_t> out;
    put16(out, addString(path));
    add(node, p, out);
}

std::vector<uint8_t> SceneWriter::bytes() const
{
    std::vector<uint8_t> out;
    for (char c : scene_format::MAGIC)
        put8(out, uint8_t(c));
    put16(out, scene_format::VERSION);
    put16(out, uint32_t(nodes_.size()));
    put32(out, uint32_t(strings_.size()));
    put8(out, settings_.layout == SceneLayout::Single ? 1 : 0);
    put8(out, settings_.screen == Screen::Bottom ? 1 : 0);
    put16(out, 0);
    for (LayerRole r : settings_.plan.roles)
        put8(out, uint8_t(r));
    for (uint32_t n : settings_.plan.names)
        put32(out, n);
    for (const BankSetting &b : settings_.recipe.banks)
        put8(out, uint8_t(unsigned(b.use) | unsigned(b.offset) << 4));
    for (int i = 0; i < 3; i++)
        put8(out, 0);
    out.insert(out.end(), strings_.begin(), strings_.end());

    for (const NodeRecord &n : nodes_)
    {
        put32(out, n.type);
        put16(out, uint32_t(n.parent) & 0xFFFF); // -1 becomes 0xFFFF; the loader reads it back as int16
        put16(out, n.nameOffset);
        put8(out, uint32_t(n.props.size()));
        for (const PropertyValue &p : n.props)
        {
            put32(out, p.id);
            put8(out, uint32_t(p.value.size()));
            out.insert(out.end(), p.value.begin(), p.value.end());
        }
    }
    put16(out, uint32_t(connections_.size()));
    for (const ConnectionRecord &c : connections_)
    {
        put16(out, uint32_t(c.from));
        put32(out, c.signal);
        put16(out, uint32_t(c.to));
        put32(out, c.method);
    }
    put16(out, uint32_t(groups_.size()));
    for (const auto &[node, group] : groups_)
    {
        put16(out, uint32_t(node));
        put32(out, group);
    }
    return out;
}

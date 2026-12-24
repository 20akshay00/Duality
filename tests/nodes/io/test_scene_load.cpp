// Tests for scenes from data: the binary format (via SceneWriter), the loader,
// NodeRef, scene memory, unloading and deferred scene changes.

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/io/scene_loader.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>
#include <vector>

// --- A game type with node references ---------------------------------------------------

class Turret : public Node2D
{
    DL_NODE(Turret, Node2D)

public:
    int ammo = 5;
    NodeRef<Sprite2D> barrel;
    NodeRef<Node2D> spare; // never set by the scenes below: stays empty

    static inline int constructed = 0, destroyed = 0;
    bool barrelReadyInReady = false;

    Turret() { constructed++; }
    ~Turret() override { destroyed++; }

    void ready() override { barrelReadyInReady = barrel && std::strcmp(barrel->name(), "barrel") == 0; }
};

DL_TYPE(Turret, DL_FIELD(ammo), DL_FIELD(barrel), DL_FIELD(spare));

namespace {

void noPixels(Canvas &) {}
Texture arrowTex = Texture::procedural("load_arrow", 32, 32, noPixels);
Texture blockTex = Texture::procedural("load_block", 8, 8, noPixels);

// A scene's bytes and its SceneData, kept together (nodes point into the bytes).
struct TestScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    TestScene(const char *name, const SceneWriter &w) : bytes(w.bytes()), data{name, bytes.data(), 0}
    {
        data.size = uint32_t(bytes.size());
    }
    TestScene(const char *name, std::vector<uint8_t> raw) : bytes(std::move(raw)), data{name, bytes.data(), 0}
    {
        data.size = uint32_t(bytes.size());
    }
};

// The node_tree demo, as data.
SceneWriter demoScene()
{
    SceneWriter w;
    int demo = w.addNode("Node2D", "demo");
    int sun = w.addNode("Sprite2D", "sun", demo);
    w.setTexture(sun, "texture", "load_arrow");
    w.setVec2(sun, "position", Vector2{128, 96});
    int moon = w.addNode("Sprite2D", "moon", sun);
    w.setTexture(moon, "texture", "load_arrow");
    w.setVec2(moon, "position", Vector2{56, 0});
    w.setVec2(moon, "scale", Vector2{0.5_fx, 0.5_fx});
    w.setInt(moon, "zIndex", 1);
    int ring = w.addNode("Node2D", "ring", sun);
    int b0 = w.addNode("Sprite2D", "b0", ring);
    w.setTexture(b0, "texture", "load_block");
    w.setVec2(b0, "position", Vector2{30, 0});
    int cursor = w.addNode("Sprite2D", "cursor", demo);
    w.setTexture(cursor, "texture", "load_arrow");
    w.setEnum(cursor, "screens", int32_t(Screens::Bottom));
    w.setAngle(cursor, "rotation", 4096);
    w.setBool(cursor, "visible", false);
    return w;
}

SceneWriter turretScene()
{
    SceneWriter w;
    int t = w.addNode("Turret", "turret");
    w.setInt(t, "ammo", 7);
    w.setNodePath(t, "barrel", "gun/barrel");
    int gun = w.addNode("Node2D", "gun", t);
    w.addNode("Sprite2D", "barrel", gun);
    return w;
}

std::string panicMessage(SceneTree &tree, const SceneData &scene)
{
    try { tree.loadScene(scene); }
    catch (const test::Panic &p) { return p.message; }
    return "(no panic)";
}

bool contains(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

// Registered scenes, for changeScene(name).
const TestScene sceneA("test_a", turretScene());
const TestScene sceneB("test_b", demoScene());
scenes::Registrar registerA{sceneA.data};
scenes::Registrar registerB{sceneB.data};

} // namespace

// --- Loading ------------------------------------------------------------------------------

TEST(scene_loads_nodes_properties_and_hierarchy)
{
    host_platform::reset();
    TestScene scene("demo", demoScene());
    SceneTree tree;
    tree.loadScene(scene.data);

    Node *root = tree.root();
    CHECK(root && std::strcmp(root->name(), "demo") == 0);
    CHECK(&root->type() == &Node2D::TYPE);
    CHECK(tree.currentScene() == &scene.data);

    Sprite2D *sun = root->getNode<Sprite2D>("sun");
    Sprite2D *moon = root->getNode<Sprite2D>("sun/moon");
    Sprite2D *cursor = root->getNode<Sprite2D>("cursor");
    CHECK(sun->position == (Vector2{128, 96}));
    CHECK(moon->scale == (Vector2{0.5_fx, 0.5_fx}));
    CHECK(moon->zIndex == 1);
    CHECK(root->findNode("sun/ring/b0") != nullptr);
    CHECK(cursor->screens() == Screens::Bottom);
    CHECK(cursor->rotation == 4096);
    CHECK(!cursor->visible);
    CHECK(sun->scale == (Vector2{1, 1})); // not in the file: the constructor's default

    // Names point into the scene's bytes (not copied).
    const char *bytesBegin = reinterpret_cast<const char *>(scene.bytes.data());
    CHECK(sun->name() >= bytesBegin && sun->name() < bytesBegin + scene.bytes.size());

    // Entering the tree acquired the textures: sun + moon on top, cursor on the bottom.
    CHECK(arrowTex.users(Engine::Main) == 2);
    CHECK(arrowTex.users(Engine::Sub) == 1);
    CHECK(blockTex.users(Engine::Main) == 1);

    tree.process();
    CHECK(tree.nodeCount() == 6);
    CHECK(tree.sceneMemory().used() > 0);
}

TEST(node_refs_are_resolved_before_ready)
{
    TestScene scene("turret", turretScene());
    SceneTree tree;
    tree.loadScene(scene.data);

    Turret *turret = tree.root()->as<Turret>();
    CHECK(turret != nullptr);
    CHECK(turret->ammo == 7);
    CHECK(turret->barrelReadyInReady);
    CHECK(turret->barrel.get() == turret->getNode<Sprite2D>("gun/barrel"));
    CHECK(!turret->spare);
    CHECK_PANICS(turret->spare->rotation = 1); // using an empty NodeRef is a clear error
}

// --- Unloading and changing scenes ------------------------------------------------------------

TEST(unload_destroys_nodes_releases_textures_and_resets_memory)
{
    host_platform::reset();
    TestScene scene("demo", demoScene());
    SceneTree tree;
    tree.loadScene(scene.data);
    CHECK(arrowTex.users(Engine::Main) == 2);

    tree.unload();
    CHECK(tree.root() == nullptr);
    CHECK(tree.currentScene() == nullptr);
    CHECK(tree.sceneMemory().used() == 0);
    CHECK(arrowTex.users(Engine::Main) == 0 && arrowTex.users(Engine::Sub) == 0);
    CHECK(host_platform::counters().liveTiles[0] == 0 && host_platform::counters().liveTiles[1] == 0);

    int destroyedBefore = Turret::destroyed;
    TestScene turrets("turret", turretScene());
    tree.loadScene(turrets.data);
    tree.unload();
    CHECK(Turret::destroyed == destroyedBefore + 1); // its destructor ran
}

TEST(change_scene_waits_for_the_end_of_the_frame)
{
    SceneTree tree;
    tree.loadScene(sceneA.data);
    Node *oldRoot = tree.root();
    int destroyedBefore = Turret::destroyed;

    tree.changeScene("test_b");
    CHECK(tree.root() == oldRoot); // nothing happens yet
    tree.process();                // the old scene still runs this frame
    tree.applySceneChange();       // the app loop does this at the end of the frame

    CHECK(tree.currentScene() == &sceneB.data);
    CHECK(std::strcmp(tree.root()->name(), "demo") == 0);
    CHECK(Turret::destroyed == destroyedBefore + 1);

    tree.applySceneChange(); // nothing pending: no-op
    CHECK(tree.currentScene() == &sceneB.data);
    CHECK_PANICS(tree.changeScene("no_such_scene"));
    CHECK(scenes::find("test_a") == &sceneA.data);
}

TEST(set_root_unloads_a_loaded_scene)
{
    SceneTree tree;
    tree.loadScene(sceneB.data);
    Node2D codeRoot;
    tree.setRoot(codeRoot);
    CHECK(tree.root() == &codeRoot);
    CHECK(tree.currentScene() == nullptr);
    CHECK(tree.sceneMemory().used() == 0);
    tree.unload(); // detach before codeRoot goes out of scope
}

// --- Rejected data: checked before anything is built ----------------------------------------

TEST(bad_scenes_are_rejected_with_names)
{
    SceneTree tree;
    int constructedBefore = Turret::constructed;

    {
        std::vector<uint8_t> bytes = turretScene().bytes();
        bytes[0] = 'X';
        CHECK(contains(panicMessage(tree, TestScene("magic", bytes).data), "not a duality scene"));
    }
    {
        std::vector<uint8_t> bytes = turretScene().bytes();
        bytes[4] = 99; // version
        CHECK(contains(panicMessage(tree, TestScene("version", bytes).data), "format version 99"));
    }
    {
        std::vector<uint8_t> bytes = turretScene().bytes();
        bytes.pop_back();
        CHECK(contains(panicMessage(tree, TestScene("short", bytes).data), "data ends early"));
        bytes.push_back(0);
        bytes.push_back(0);
        CHECK(contains(panicMessage(tree, TestScene("long", bytes).data), "unexpected bytes"));
    }
    {
        SceneWriter w;
        int r = w.addNode("Node2D", "root");
        w.addNode("Sprite2d", "oops", r); // typo: unknown type
        CHECK(contains(panicMessage(tree, TestScene("type", w).data), "node 'oops': unknown type"));
    }
    {
        // Problems in the LAST node: nothing earlier may have been constructed.
        SceneWriter w;
        int t = w.addNode("Turret", "t");
        int s = w.addNode("Sprite2D", "s", t);
        w.setInt(s, "zz", 1); // no such property
        CHECK(contains(panicMessage(tree, TestScene("prop", w).data), "Sprite2D has no property"));
    }
    CHECK(Turret::constructed == constructedBefore);
    {
        SceneWriter w;
        int r = w.addNode("Sprite2D", "s");
        w.setRaw(r, core::hashName("zIndex"), {1, 2}); // int needs 4 bytes
        CHECK(contains(panicMessage(tree, TestScene("size", w).data), "'zIndex' is 2 bytes, expected 4"));
    }
    {
        SceneWriter w;
        int r = w.addNode("StaticBody2D", "b");
        std::vector<uint8_t> points(1 + 8 * 2, 0);
        points[0] = 3; // says 3 points, holds 2
        w.setRaw(r, core::hashName("polygon"), points);
        CHECK(contains(panicMessage(tree, TestScene("points", w).data), "'polygon' says 3 points in 17 bytes"));
        SceneWriter v;
        v.setRaw(v.addNode("StaticBody2D", "b"), core::hashName("polygon"), {1, 2}); // not 1 + 8n
        CHECK(contains(panicMessage(tree, TestScene("points2", v).data), "'polygon' is 2 bytes, expected 1 + 8n"));
    }
    {
        SceneWriter w;
        int r = w.addNode("Sprite2D", "s");
        w.setEnum(r, "screens", 7);
        CHECK(contains(panicMessage(tree, TestScene("enum", w).data), "7 is not a Screens"));
    }
    {
        SceneWriter w;
        int r = w.addNode("Sprite2D", "s");
        w.setTexture(r, "texture", "no_such_texture");
        CHECK(contains(panicMessage(tree, TestScene("tex", w).data), "unknown texture"));
    }
    {
        SceneWriter w;
        int t = w.addNode("Turret", "t");
        w.setNodePath(t, "barrel", "gun/barel"); // typo in a path
        w.addNode("Node2D", "gun", t);
        CHECK(contains(panicMessage(tree, TestScene("ref", w).data), "'gun' has no child 'barel'"));
    }
    CHECK(tree.root() == nullptr);
}

TEST(scene_too_big_for_scene_memory_is_rejected_up_front)
{
    SceneWriter w;
    int root = w.addNode("Node2D", "root");
    for (int i = 0; i < 1000; i++) // 1000 sprites: well over 64 KB on any platform
        w.addNode("Sprite2D", "s", root);
    TestScene big("big", w);

    SceneTree tree;
    std::string message = panicMessage(tree, big.data);
    CHECK(contains(message, "scene 'big': needs"));
    CHECK(contains(message, "of scene memory"));
    CHECK(tree.sceneMemory().used() == 0); // nothing was built
}

// The two screens' trees share one block (scene_stage.h): the check counts what the other end
// already uses, so a scene that fits the block but not what's left is still refused up front.
TEST(scene_too_big_for_what_the_other_screen_left_is_rejected_up_front)
{
    SceneWriter w;
    int root = w.addNode("Node2D", "root");
    for (int i = 0; i < 8; i++)
        w.addNode("Sprite2D", "s", root);
    TestScene small("small", w);
    const size_t need = checkScene(small.data).memory;

    alignas(std::max_align_t) static uint8_t block[16 * 1024];
    BumpAllocator top("scene (top)", block, sizeof block), bottom("scene (bottom)", block, sizeof block);
    BumpAllocator::shareBlock(top, bottom);
    bottom.alloc(sizeof block - need / 2, 1); // the other screen's scene leaves half of what it needs
    CHECK(need < sizeof block && top.available() < need);

    std::string message;
    try { loadScene(small.data, top); }
    catch (const test::Panic &p) { message = p.message; }
    CHECK(contains(message, "scene 'small': needs"));
    CHECK(top.used() == 0); // nothing was built
}

// A registered scene's bytes never change, so the loader checks them at the first load only. A
// byte past the end, counted in only after that load, would fail the check: the second load skips
// it. New bytes (a PC host reload) are checked again.
TEST(registered_scene_is_checked_at_its_first_load_only)
{
    std::vector<uint8_t> raw = demoScene().bytes();
    const uint32_t size = uint32_t(raw.size());
    raw.push_back(0); // the stray byte
    static TestScene scene("checked_once", raw);
    scene.data.size = size;
    static scenes::Registrar registered(scene.data);

    SceneTree tree;
    tree.loadScene(scene.data);
    scene.data.size = size + 1;
    tree.loadScene(scene.data); // the stray byte isn't seen
    CHECK(tree.root() != nullptr);

    TestScene unlisted("unlisted", raw); // the same bytes outside the list: checked
    CHECK_PANICS(tree.loadScene(unlisted.data));

    static std::vector<uint8_t> reloaded = raw; // new bytes for the listed scene
    scene.data.bytes = reloaded.data();
    CHECK_PANICS(tree.loadScene(scene.data));
    scene.data.size = size; // valid again: other tests walk the list
}

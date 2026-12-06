// Tests for spawning and freeing (step 4a): the Scene property type, ScenePool,
// queueFree and its end-of-frame application, and global transforms of nodes
// that enter the tree mid-frame.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>
#include <vector>

// --- Game types ---------------------------------------------------------------------------

class Shot : public Node2D
{
    DL_NODE(Shot, Node2D)

public:
    int damage = 1;
    Vector2 globalAtReady;

    static inline int constructed = 0, destroyed = 0, readied = 0;
    Shot() { constructed++; }
    ~Shot() override { destroyed++; }
    void ready() override
    {
        readied++;
        globalAtReady = globalPosition();
    }
};

DL_TYPE(Shot, DL_FIELD(damage));

class Spawner : public Node2D
{
    DL_NODE(Spawner, Node2D)

public:
    const SceneData *shotScene = nullptr;
    int maxShots = 3;
    ScenePool<Shot> pool;

    void ready() override
    {
        if (shotScene)
            pool.init(*this, *shotScene, maxShots);
    }
};

DL_TYPE(Spawner, DL_FIELD(shotScene), DL_FIELD(maxShots));

namespace {

struct TestScene
{
    std::vector<uint8_t> bytes;
    SceneData data;
    TestScene(const char *name, const SceneWriter &w) : bytes(w.bytes()), data{name, bytes.data(), 0}
    {
        data.size = uint32_t(bytes.size());
    }
};

// A Shot (positioned 5 px right of where it's added) with a child.
const SceneData &shotScene()
{
    static TestScene scene("pool_shot", [] {
        SceneWriter w;
        int shot = w.addNode("Shot", "shot");
        w.setVec2(shot, "position", Vector2{5, 0});
        w.setInt(shot, "damage", 4);
        w.addNode("Node2D", "trail", shot);
        return w;
    }());
    static scenes::Registrar registrar(scene.data); // so Scene properties can find it
    return scene.data;
}

// The level: a Spawner at (100, 50) with a container for the shots.
const SceneData &levelScene()
{
    shotScene();
    static TestScene scene("pool_level", [] {
        SceneWriter w;
        int spawner = w.addNode("Spawner", "spawner");
        w.setScene(spawner, "shotScene", "pool_shot");
        w.setVec2(spawner, "position", Vector2{100, 50});
        w.addNode("Node2D", "shots", spawner);
        return w;
    }());
    return scene.data;
}

// A scene whose root isn't a Shot.
const SceneData &plainScene()
{
    static TestScene scene("pool_plain", [] {
        SceneWriter w;
        w.addNode("Node2D", "plain");
        return w;
    }());
    return scene.data;
}

Spawner &load(SceneTree &tree)
{
    tree.loadScene(levelScene());
    return *tree.root()->as<Spawner>();
}

} // namespace

// --- Scene property ----------------------------------------------------------------------

TEST(scene_property_names_a_scene)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    CHECK(spawner.shotScene == &shotScene());
    CHECK(scenes::find(core::hashName("pool_shot")) == &shotScene());

    // The converter checks the name against the game's scenes, with suggestions.
    const char *json = R"({ "nodes": [ { "name": "s", "type": "Spawner", "props": { "shotScene": "pool_shoot" } } ] })";
    ConvertResult bad = convertScene(json, {"pool_shot", "pool_level"});
    CHECK(!bad.ok() && bad.errors[0].find("did you mean 'pool_shot'") != std::string::npos);
    CHECK(convertScene(R"({ "nodes": [ { "name": "s", "type": "Spawner", "props": { "shotScene": "pool_shot" } } ] })",
                       {"pool_shot"}).ok());
}

// --- Spawning -----------------------------------------------------------------------------

TEST(pool_spawns_instances_into_slots_from_scene_memory)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    Node &shots = *spawner.getNode<Node2D>("shots");
    CHECK(spawner.pool.capacity() == 3 && spawner.pool.active() == 0);
    CHECK(spawner.pool.slotBytes() > 0);
    CHECK(tree.sceneMemory().used() >= 3 * spawner.pool.slotBytes()); // taken in ready()

    int readied = Shot::readied;
    Shot *a = spawner.pool.spawn(shots);
    Shot *b = spawner.pool.spawn(shots);
    CHECK(a != b && a->damage == 4);
    CHECK(a->parent() == &shots && a->isInsideTree());
    CHECK(a->findNode("trail") != nullptr);
    CHECK(Shot::readied == readied + 2);
    CHECK(spawner.pool.active() == 2);

    spawner.pool.spawn(shots);
    CHECK_PANICS(spawner.pool.spawn(shots)); // full: 3 of 3
}

TEST(spawned_nodes_have_their_global_transform_in_ready)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    tree.propagate();
    Shot *s = spawner.pool.spawn(*spawner.getNode<Node2D>("shots"));
    CHECK(s->globalAtReady == (Vector2{105, 50})); // spawner (100, 50) + its own (5, 0)

    // The same for scenes: the root's children see their place in ready().
    Node2D parent;
    parent.position = Vector2{10, 10};
    tree.unload();
    tree.setRoot(parent);
    CHECK(parent.globalPosition() == (Vector2{10, 10}));
    tree.unload();
}

// --- Freeing ------------------------------------------------------------------------------

TEST(queue_free_waits_for_the_end_of_the_frame_then_reuses_the_slot)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    Node &shots = *spawner.getNode<Node2D>("shots");
    Shot *a = spawner.pool.spawn(shots);
    int destroyed = Shot::destroyed;

    a->queueFree();
    a->queueFree(); // twice: no effect
    CHECK(a->isQueuedForFree());
    tree.process();
    CHECK(Shot::destroyed == destroyed && a->isInsideTree()); // still valid this frame

    tree.applyFrees();
    CHECK(Shot::destroyed == destroyed + 1);
    CHECK(spawner.pool.active() == 0);
    CHECK(shots.findNode("shot") == nullptr);

    Shot *again = spawner.pool.spawn(shots);
    CHECK(again == a); // the same slot, so the same address
    CHECK(!again->isQueuedForFree());
}

TEST(queue_free_of_a_container_releases_the_instances_inside)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    Node2D &shots = *spawner.getNode<Node2D>("shots");
    Shot *a = spawner.pool.spawn(shots);
    spawner.pool.spawn(shots);
    int destroyed = Shot::destroyed;

    a->findNode("trail")->queueFree(); // inside an instance, queued together with...
    a->queueFree();                    // ...the instance itself
    shots.queueFree();                 // ...and the level node holding everything
    tree.applyFrees();

    CHECK(Shot::destroyed == destroyed + 2);
    CHECK(spawner.pool.active() == 0);
    CHECK(shots.parent() == nullptr && !shots.isInsideTree()); // a level node: detached, not destroyed
}

TEST(unloading_destroys_live_instances)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    spawner.pool.spawn(*spawner.getNode<Node2D>("shots"));
    spawner.pool.spawn(spawner); // instances can go anywhere
    int destroyed = Shot::destroyed;
    tree.unload();
    CHECK(Shot::destroyed == destroyed + 2);
    CHECK(tree.sceneMemory().used() == 0);

    // A scene change does the same, and the new scene's pool starts empty.
    Spawner &again = load(tree);
    again.pool.spawn(again);
    tree.changeScene(levelScene());
    tree.applySceneChange();
    CHECK(tree.root()->as<Spawner>()->pool.active() == 0);
}

TEST(pool_and_queue_free_mistakes_are_reported)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    CHECK_PANICS(spawner.queueFree()); // the root: use changeScene

    Node2D loose;
    CHECK_PANICS(loose.queueFree()); // not in the tree

    ScenePool<Shot> wrongRoot;
    CHECK_PANICS(wrongRoot.init(spawner, plainScene(), 2)); // root is a Node2D, not a Shot

    ScenePool<Shot> notInTree;
    CHECK_PANICS(notInTree.init(loose, shotScene(), 2));

    ScenePool<Shot> twice;
    twice.init(spawner, shotScene(), 1);
    CHECK_PANICS(twice.init(spawner, shotScene(), 1));
}

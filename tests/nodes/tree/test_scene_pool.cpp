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

// The pool itself as the Scene property, never set up by hand.
class PropertySpawner : public Node2D
{
    DL_NODE(PropertySpawner, Node2D)

public:
    ScenePool<Shot> shots;
};

DL_TYPE(PropertySpawner, DL_FIELD(shots));

// A root that is a Shot and owns a pool: what an instance can't have.
class SplittingShot : public Shot
{
    DL_NODE(SplittingShot, Shot)

public:
    ScenePool<Shot> splinters;
};

DL_TYPE(SplittingShot, DL_FIELD(splinters));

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

TEST(pool_without_a_capacity_grows_and_reuses_its_slots)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    ScenePool<Shot> pool;
    const size_t before = tree.sceneMemory().used();
    pool.init(spawner, shotScene());
    CHECK(pool.capacity() == 0 && !pool.full());
    CHECK(tree.sceneMemory().used() == before); // nothing until the first spawn

    // Past the first batch: the instances already there stay where they are.
    std::vector<Shot *> shots{pool.spawn(spawner)};
    const int firstBatch = pool.capacity();
    CHECK(firstBatch >= 1);
    while (int(shots.size()) < firstBatch + 1)
        shots.push_back(pool.spawn(spawner));
    CHECK(pool.capacity() > firstBatch && pool.active() == firstBatch + 1);
    for (Shot *s : shots)
        CHECK(s->damage == 4 && s->parent() == &spawner);

    // Freed slots of both batches are used again: no more memory, however many are spawned.
    const size_t grown = tree.sceneMemory().used();
    const int destroyed = Shot::destroyed;
    for (int round = 0; round < 50; round++)
    {
        for (Shot *&s : shots)
            s->queueFree();
        tree.applyFrees();
        CHECK(pool.active() == 0);
        for (Shot *&s : shots)
            s = pool.spawn(spawner);
    }
    CHECK(Shot::destroyed == destroyed + 50 * int(shots.size()));
    CHECK(tree.sceneMemory().used() == grown);
}

TEST(growing_pool_is_full_when_scene_memory_is)
{
    SceneTree tree(Engine::Main, 8 * 1024, 4 * 1024);
    Spawner &spawner = load(tree);
    ScenePool<Shot> pool;
    pool.init(spawner, shotScene());
    while (!pool.full() && pool.active() < 1000)
        pool.spawn(spawner); // never panics while full() is false
    CHECK(pool.active() > 0 && pool.active() < 1000);
    CHECK(pool.active() == pool.capacity());
    CHECK_PANICS(pool.spawn(spawner));

    // A freed slot is enough to go on.
    spawner.findNode("shot")->queueFree();
    tree.applyFrees();
    CHECK(!pool.full());
    pool.spawn(spawner);
    CHECK(pool.full());
}

TEST(pool_with_a_capacity_is_full_at_it)
{
    SceneTree tree;
    Spawner &spawner = load(tree);
    for (int i = 0; i < 3; i++)
    {
        CHECK(!spawner.pool.full());
        spawner.pool.spawn(spawner);
    }
    CHECK(spawner.pool.full() && spawner.pool.capacity() == 3);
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

    ScenePool<Shot> noCapacity;
    CHECK_PANICS(noCapacity.init(spawner, shotScene(), 0)); // 0 isn't "grow": leave the number out

    ScenePool<Shot> twice;
    twice.init(spawner, shotScene(), 1);
    CHECK_PANICS(twice.init(spawner, shotScene(), 1));
}

// --- The pool as a property ---------------------------------------------------------------

namespace {

const SceneData &propertyLevel(const char *name, const char *shots)
{
    shotScene();
    plainScene();
    static scenes::Registrar plain(plainScene());
    auto *scene = new TestScene(name, [&] {
        SceneWriter w;
        int spawner = w.addNode("PropertySpawner", "spawner");
        if (shots)
            w.setScene(spawner, "shots", shots);
        return w;
    }());
    return scene->data;
}

} // namespace

TEST(pool_property_spawns_without_init)
{
    SceneTree tree;
    tree.loadScene(propertyLevel("pool_property", "pool_shot"));
    PropertySpawner &spawner = *tree.root()->as<PropertySpawner>();
    CHECK(spawner.shots.scene() == &shotScene());
    CHECK(tree.firstPool() == nullptr && !spawner.shots.full()); // no memory before the first spawn

    Shot *shot = spawner.shots.spawn(spawner);
    CHECK(shot->damage == 4 && spawner.shots.active() == 1 && spawner.shots.grows());
    CHECK(tree.firstPool() == &spawner.shots);
    shot->queueFree();
    tree.applyFrees();
    CHECK(spawner.shots.active() == 0);
    CHECK(spawner.shots.spawn(spawner) == shot); // the same slot

    // The property reads back as its scene, and doesn't change once the slots have their size.
    const Property *p = PropertySpawner::TYPE.findProperty("shots");
    CHECK(p && p->type == PropType::Scene);
    const SceneData *value = nullptr, *other = &plainScene();
    p->set(spawner, &other);
    p->get(spawner, &value);
    CHECK(value == &shotScene());

    // The scene goes and comes back: a new pool, from nothing.
    tree.changeScene(propertyLevel("pool_property_again", "pool_shot"));
    tree.applySceneChange();
    CHECK(tree.firstPool() == nullptr);
    CHECK(tree.root()->as<PropertySpawner>()->shots.spawn(*tree.root()) != nullptr);
}

TEST(pool_property_takes_a_capacity)
{
    SceneTree tree;
    tree.loadScene(propertyLevel("pool_property_capacity", "pool_shot"));
    PropertySpawner &spawner = *tree.root()->as<PropertySpawner>();
    spawner.shots.init(spawner, 2);
    CHECK(spawner.shots.capacity() == 2 && !spawner.shots.grows());
    spawner.shots.spawn(spawner);
    CHECK_PANICS(spawner.shots.init(spawner)); // set up already
    spawner.shots.spawn(spawner);
    CHECK(spawner.shots.full());
    CHECK_PANICS(spawner.shots.spawn(spawner));
}

TEST(pool_property_mistakes_are_reported)
{
    SceneTree tree;
    tree.loadScene(propertyLevel("pool_property_empty", nullptr));
    PropertySpawner &empty = *tree.root()->as<PropertySpawner>();
    CHECK_PANICS(empty.shots.spawn(empty)); // no scene chosen
    CHECK_PANICS(empty.shots.init(empty));

    SceneTree wrongTree;
    wrongTree.loadScene(propertyLevel("pool_property_wrong", "pool_plain"));
    PropertySpawner &wrong = *wrongTree.root()->as<PropertySpawner>();
    CHECK_PANICS(wrong.shots.spawn(wrong)); // the root is a Node2D, not a Shot

    // A pool inside an instance, found by the pool's own address.
    static TestScene splitting("pool_splitting", [] {
        SceneWriter w;
        int shot = w.addNode("SplittingShot", "shot");
        w.setScene(shot, "splinters", "pool_shot");
        return w;
    }());
    static scenes::Registrar registrar(splitting.data);
    SceneTree nestedTree;
    nestedTree.loadScene(propertyLevel("pool_property_nested", "pool_splitting"));
    PropertySpawner &outer = *nestedTree.root()->as<PropertySpawner>();
    SplittingShot *shot = outer.shots.spawn(outer)->as<SplittingShot>();
    CHECK(shot != nullptr);
    CHECK_PANICS(shot->splinters.spawn(outer));
}

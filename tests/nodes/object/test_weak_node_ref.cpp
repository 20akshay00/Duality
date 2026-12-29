// Tests for WeakNodeRef: empty as soon as its node is freed, however that happens.

#include "duality/asset_pipeline/scenes/scene_writer.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/weak_node_ref.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <optional>
#include <vector>

namespace {

// A Node2D with a child, `turret`.
const SceneData &enemyScene()
{
    static const std::vector<uint8_t> bytes = [] {
        SceneWriter w;
        const int enemy = w.addNode("Node2D", "enemy");
        w.addNode("Node2D", "turret", enemy);
        return w.bytes();
    }();
    static const SceneData data{"weak_enemy", bytes.data(), uint32_t(bytes.size())};
    return data;
}

} // namespace

TEST(weak_ref_empties_with_its_node)
{
    WeakNodeRef<Node2D> a, b;
    CHECK(!a && a.get() == nullptr);
    CHECK_PANICS(a->position.x = 1);

    std::optional<Node2D> node, other;
    node.emplace();
    other.emplace();
    a = &*node;
    b = a;
    WeakNodeRef<Node2D> c = &*other;
    CHECK(a && &*a == &*node && b.get() == a.get());
    a->position.x = 3;
    CHECK(node->position.x == 3);

    node.reset();
    CHECK(!a && !b && c.get() == &*other); // every reference to it, and no other
    node.emplace();                        // in the same memory
    CHECK(!a && !b);

    a = &*node;
    a = &*other; // points elsewhere
    node.reset();
    CHECK(a.get() == &*other);
    a = nullptr;
    CHECK(!a);
}

TEST(weak_ref_may_go_before_its_node)
{
    std::optional<Node2D> node;
    node.emplace();
    std::optional<WeakNodeRef<Node2D>> first(&*node), middle(&*node), last(&*node);
    middle.reset(); // out of the middle of the list, then off each end
    last.reset();
    CHECK(*first);
    WeakNodeRef<Node2D> another = *first;
    first.reset();
    node.reset();
    CHECK(!another);
}

TEST(weak_ref_follows_a_pool_instance)
{
    SceneTree tree;
    Node2D root;
    tree.setRoot(root);
    ScenePool<Node2D> pool;
    pool.init(root, enemyScene(), 1);

    Node2D *enemy = pool.spawn(root);
    WeakNodeRef<Node2D> target = enemy;
    WeakNodeRef<Node2D> part = enemy->getNode<Node2D>("turret");
    CHECK(target && part);

    enemy->queueFree();
    CHECK(!target);          // at once
    CHECK(part);             // there until the end of the frame
    tree.applyFrees();
    CHECK(!target && !part);

    CHECK(pool.spawn(root) == enemy); // the slot again, with a new enemy
    CHECK(!target && !part);
}

TEST(weak_ref_to_a_freed_node_of_the_scene_itself)
{
    // Its memory stays until the scene changes, but the node is gone for the game.
    SceneTree tree;
    Node2D root, wall, door;
    tree.setRoot(root);
    root.addChild(wall);
    wall.addChild(door);
    WeakNodeRef<Node2D> toWall = &wall, toDoor = &door;

    root.removeChild(wall);
    CHECK(toWall && toDoor); // only out of the tree
    root.addChild(wall);

    wall.queueFree();
    tree.applyFrees();
    CHECK(!toWall && !toDoor);
}

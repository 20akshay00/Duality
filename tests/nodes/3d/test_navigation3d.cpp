// Tests for G12b's nodes: a NavigationAgent3D walking its body around a wall the bake found, a flier
// crossing it, and setBlocked() closing the way.

#include "duality/asset_pipeline/navigation/navigation_baker.h"
#include "duality/nodes/3d/navigation/navigation_agent3d.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <list>
#include <optional>

namespace {

int reachedCount = 0, noPathCount = 0;
void onReached() { ++reachedCount; }
void onNoPath() { ++noPathCount; }

// An 8 x 8 m floor in 0.5 m cells, a 1.5 m wall across x = 4 m from z = 0 to 6 m (open beyond), and
// an enemy at (2, 1) heading for (6, 1) on the other side.
struct Level3D
{
    Node3D root;
    NavigationRegion3D region;
    std::list<StaticBody3D> boxes;
    CharacterBody3D enemy;
    NavigationAgent3D agent;
    SceneTree tree;
    BakedNavigation baked;
    NavigationBake bake{};

    explicit Level3D(NavigationMode3D mode)
    {
        host_platform::reset();
        region.columns = region.rows = 16;
        region.cellSize = 0.5;
        root.addChild(region);
        box({4, -0.5, 4}, {4, 0.5, 4});     // the floor
        box({4, 0.75, 3}, {0.1, 0.75, 3});  // the wall
        enemy.radius = 0.25;
        enemy.height = 1;
        enemy.mask = 1;
        enemy.position = {2, 0.5, 1};
        agent.mode = mode;
        agent.speed = 4;
        enemy.addChild(agent);
        root.addChild(enemy);
        tree.setRoot(root);
        tree.propagate();
        tree.physics3d().update();
        std::string error;
        CHECK(bakeNavigation(region, tree.physics3d(), baked, error));
        bake = baked.view();
        region.useBake(&bake);
        reachedCount = noPathCount = 0;
        agent.reached.connect<&onReached>();
        agent.noPath.connect<&onNoPath>();
    }
    ~Level3D() { tree.unload(); }

    void box(Vector3 centre, Vector3 half)
    {
        StaticBody3D &b = boxes.emplace_back();
        b.shape = CollisionShape3D::Box;
        b.position = centre;
        b.halfSize = half;
        root.addChild(b);
    }

    void frames(int n)
    {
        for (int i = 0; i < n; ++i)
        {
            tree.process();
            tree.propagate();
            tree.physics3d().update();
        }
    }
};

} // namespace

// A region in a code-built tree that is destroyed without unloading it: the region leaves the tree in
// ~Node, after its own part is gone. The second one is built where the first was, as the stack does
// between tests: a region left in the list would then link to itself.
struct RegionInTree3D
{
    Node3D root;
    NavigationRegion3D region;
    SceneTree tree;

    RegionInTree3D()
    {
        host_platform::reset();
        root.addChild(region);
        tree.setRoot(root);
    }
};

TEST(navigation_region3d_destroyed_inside_a_tree_leaves_the_region_list)
{
    std::optional<RegionInTree3D> level;
    level.emplace();
    level.reset();
    level.emplace();

    CHECK(NavigationRegion3D::only(&level->tree) == &level->region);
}

TEST(navigation_agent3d_walks_around_the_wall)
{
    Level3D level(NavigationMode3D::Walk);
    level.agent.setTarget({6, 0.5, 1});
    level.frames(10);
    CHECK(level.agent.isMoving());
    level.frames(600);
    CHECK(reachedCount == 1 && noPathCount == 0);
    const Vector3 at = level.enemy.globalPosition();
    CHECK(at.x > 5 && at.z < 2);
    CHECK(level.enemy.isOnFloor()); // gravity kept it down
}

TEST(navigation_agent3d_walker_detours_where_the_flier_goes_straight)
{
    // After a second the walker has gone towards the gap (z grows); the flier straight over (z stays).
    Level3D walker(NavigationMode3D::Walk);
    walker.agent.setTarget({6, 0.5, 1});
    walker.frames(60);
    CHECK(walker.enemy.globalPosition().z > 2);

    Level3D flier(NavigationMode3D::Fly);
    flier.agent.setTarget({6, 0.5, 1});
    flier.frames(240);
    CHECK(reachedCount == 1);
    const Vector3 at = flier.enemy.globalPosition();
    CHECK(at.z < fx12(1.5) && at.y > fx12(1.5)); // at its height, never round the end of the wall
}

TEST(navigation_agent3d_set_blocked_closes_the_way)
{
    Level3D level(NavigationMode3D::Walk);
    level.region.setBlocked(6, 12, 4, 4, true); // the gap beyond the wall's end
    level.agent.setTarget({6, 0.5, 1});
    level.frames(30);
    CHECK(noPathCount == 1 && !level.agent.isMoving());
    level.region.setBlocked(6, 12, 4, 4, false);
    level.agent.setTarget({6, 0.5, 1});
    level.frames(600);
    CHECK(reachedCount == 1);
}

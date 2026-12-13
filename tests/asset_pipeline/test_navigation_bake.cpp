// Tests for G12b's bake (asset_pipeline/navigation/): small levels of boxes built in code, baked with
// the engine's own physics, and the overrides' text.

#include "duality/asset_pipeline/navigation/navigation_baker.h"
#include "duality/asset_pipeline/navigation/navigation_overrides.h"
#include "duality/core/navigation/navigation_height_grid.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <list>

namespace {

constexpr int DEGREE = 32768 / 360; // binary radians, near enough for slopes

// A level: a floor 8 m along x and 2 m along z (its top at y = 0), a region over it in 0.5 m cells
// (16 x 4), and whatever boxes a test adds.
struct BakeLevel
{
    Node3D root;
    NavigationRegion3D region;
    std::list<StaticBody3D> boxes;
    SceneTree tree;

    BakeLevel()
    {
        root.setName("Level");
        region.setName("Navigation");
        region.columns = 16;
        region.rows = 4;
        region.cellSize = 0.5;
        root.addChild(region);
        box({4, -0.5, 1}, {4, 0.5, 1}); // the floor
    }
    ~BakeLevel() { tree.unload(); }

    StaticBody3D &box(Vector3 centre, Vector3 half, EulerAngles rotation = {})
    {
        StaticBody3D &b = boxes.emplace_back();
        b.shape = CollisionShape3D::Box;
        b.position = centre;
        b.halfSize = half;
        b.rotation = rotation;
        root.addChild(b);
        return b;
    }

    BakedNavigation bake()
    {
        if (!tree.root())
            tree.setRoot(root);
        tree.propagate();
        tree.physics3d().update();
        BakedNavigation out;
        std::string error;
        CHECK(bakeNavigation(region, tree.physics3d(), out, error));
        return out;
    }
};

int cellOf(const BakedNavigation &b, int x, int z) { return (z << NavigationGrid::strideShift(b.width)) | x; }
bool walkable(const BakedNavigation &b, int x, int z) { return b.flags[size_t(cellOf(b, x, z))] & nav_cell::WALKABLE; }
bool flyable(const BakedNavigation &b, int x, int z) { return b.flags[size_t(cellOf(b, x, z))] & nav_cell::FLYABLE; }
fx12 floorAt(const BakedNavigation &b, int x, int z)
{
    return b.floorY + b.heightStep * b.heights[size_t(cellOf(b, x, z))];
}
bool near(fx12 a, fx12 b) { return (a - b).raw() < 205 && (b - a).raw() < 205; } // 5 cm

} // namespace

TEST(bake_flat_floor_is_walkable_and_flyable_everywhere)
{
    BakeLevel level;
    const BakedNavigation b = level.bake();
    CHECK(b.width == 16 && b.height == 4);
    CHECK(b.walkable == 64 && b.flyable == 64);
    CHECK(near(floorAt(b, 3, 2), 0));
}

TEST(bake_ramp_within_max_slope_is_walkable_a_steeper_one_is_not)
{
    // A slab tilted 20 degrees about z over x 1..3 m: its top rises across it.
    BakeLevel gentle;
    gentle.box({2, 0, 1}, {1.2, 0.1, 1}, {0, 0, 20 * DEGREE});
    const BakedNavigation g = gentle.bake();
    CHECK(walkable(g, 4, 2) && floorAt(g, 4, 2) > 0 && floorAt(g, 5, 2) > floorAt(g, 4, 2));

    BakeLevel steep; // 60 degrees: steeper than the 45 allowed
    steep.box({2, 0, 1}, {1.2, 0.1, 1}, {0, 0, 60 * DEGREE});
    const BakedNavigation s = steep.bake();
    CHECK(!walkable(s, 4, 2));
}

TEST(bake_step_over_max_step_blocks_the_edge)
{
    // A ledge 0.5 m high over x 4..8 m; maxStep 0.3. Both floors are walkable, the step between isn't.
    BakeLevel level;
    level.box({6, 0.25, 1}, {2, 0.25, 1});
    const BakedNavigation b = level.bake();
    CHECK(walkable(b, 2, 1) && walkable(b, 12, 1));
    CHECK(near(floorAt(b, 12, 1), 0.5));
    const NavigationBake v = b.view();
    std::vector<uint8_t> flags(b.flags);
    const int units = (level.region.maxStep / v.heightStep).roundToInt();
    NavigationHeightGrid walk(v.width, v.height, v.heights, flags.data(), nav_cell::WALKABLE, units);
    CHECK(!walk.stepOpen(7, 1, 8, 1) || walk.blocked(7, 1)); // the foot of the ledge
    int cells = 0;
    CHECK(!walk.lineOpen(walk.node(2, 1), walk.node(12, 1), cells));

    BakeLevel low; // 0.2 m: within maxStep
    low.box({6, 0.1, 1}, {2, 0.1, 1});
    const BakedNavigation l = low.bake();
    std::vector<uint8_t> lowFlags(l.flags);
    const NavigationBake lv = l.view();
    NavigationHeightGrid lowWalk(lv.width, lv.height, lv.heights, lowFlags.data(), nav_cell::WALKABLE,
                                 (low.region.maxStep / lv.heightStep).roundToInt());
    cells = 0;
    CHECK(lowWalk.lineOpen(lowWalk.node(2, 1), lowWalk.node(12, 1), cells));
}

TEST(bake_low_ceiling_blocks)
{
    // A steep roof (passed through by the floor ray) over x 3..5 m: at 1 m it leaves too little room
    // for a 1.6 m agent; at 3 m there is room.
    BakeLevel low;
    low.box({4, 1.2, 1}, {1, 0.05, 1}, {0, 0, 60 * DEGREE});
    const BakedNavigation l = low.bake();
    CHECK(!walkable(l, 8, 2));

    BakeLevel high;
    high.box({4, 3.5, 1}, {1, 0.05, 1}, {0, 0, 60 * DEGREE});
    const BakedNavigation h = high.bake();
    CHECK(walkable(h, 8, 2) && near(floorAt(h, 8, 2), 0));
}

TEST(bake_grows_walls_by_the_agent_radius)
{
    // A wall 0.2 m thick at x 4.0..4.2 m, 1 m tall; radius 0.3. Cell 7 (centre 3.75) is 0.25 m from
    // it: closed; cell 6 (3.25) is 0.75 m away: open. Same on the other side.
    BakeLevel level;
    level.box({4.1, 0.5, 1}, {0.1, 0.5, 1});
    const BakedNavigation b = level.bake();
    CHECK(walkable(b, 6, 1) && !walkable(b, 7, 1) && !walkable(b, 8, 1) && walkable(b, 9, 1));
}

TEST(bake_flyable_is_free_space_at_fly_height)
{
    // flyHeight 2: a 1 m wall stays flyable above, a 3 m one doesn't.
    BakeLevel level;
    level.box({2.1, 0.5, 1}, {0.1, 0.5, 1});
    level.box({6.1, 1.5, 1}, {0.1, 1.5, 1});
    const BakedNavigation b = level.bake();
    CHECK(!walkable(b, 4, 1) && flyable(b, 4, 1));
    CHECK(!walkable(b, 12, 1) && !flyable(b, 12, 1));
}

TEST(bake_override_wins)
{
    BakeLevel level;
    level.box({4.1, 0.5, 1}, {0.1, 0.5, 1}); // the wall of the radius test
    level.region.overrides = "0 0 2 4 none\n8 1 1 1 walk";
    const BakedNavigation b = level.bake();
    CHECK(!walkable(b, 0, 0) && !flyable(b, 1, 3));
    CHECK(walkable(b, 8, 1) && !flyable(b, 8, 1));
    CHECK(walkable(b, 2, 0)); // outside the rectangles: as baked
}

TEST(bake_unreadable_overrides_are_an_error)
{
    BakeLevel level;
    level.region.overrides = "0 0 2 4 sideways";
    level.tree.setRoot(level.root);
    level.tree.propagate();
    level.tree.physics3d().update();
    BakedNavigation out;
    std::string error;
    CHECK(!bakeNavigation(level.region, level.tree.physics3d(), out, error));
    CHECK(error.find("sideways") != std::string::npos);
}

TEST(overrides_round_trip_through_cells)
{
    std::vector<NavigationOverride> parsed;
    std::string error;
    CHECK(parseOverrides("1 0 2 2 none\n\n0 3 4 1 fly", parsed, error) && parsed.size() == 2);
    const std::vector<int> cells = overridesToCells(parsed, 4, 4);
    CHECK(cells[1] == 0 && cells[0] == NOT_FORCED && cells[12] == nav_cell::FLYABLE);
    CHECK(formatOverrides(cellsToOverrides(cells, 4, 4)) == "1 0 2 2 none\n0 3 4 1 fly");
    CHECK(!parseOverrides("1 0 2", parsed, error) && error.find("line 1") == 0);
}

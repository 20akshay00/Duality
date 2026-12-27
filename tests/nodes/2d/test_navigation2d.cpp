// Tests for G12a's nodes: a NavigationRegion2D built from a tile map (and rebuilt when the map
// changes), and a NavigationAgent2D walking its body around a wall to a target.

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/navigation/navigation_agent2d.h"
#include "duality/nodes/2d/navigation/navigation_region2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <optional>

namespace {

// 16 px tiles: 0 a full box, 1 no shape (a floor picture).
const uint16_t TS_PALETTE[] = {31};
const uint8_t TS_PIXELS[64] = {};
const uint16_t TS_TICKS[] = {1};
const uint16_t TS_MAP[] = {1, 1, 1, 1, 1, 1, 1, 1};
const TextureData TS_DATA{SpriteFormat::Bpp8, 64, 16, 1, 1, TS_PALETTE, TS_PIXELS, TS_TICKS, 0, nullptr,
                          TextureKind::Background, 1, TS_MAP};
Texture tsImage = Texture::fromData("test/nav_tiles_image", TS_DATA);
constexpr int16_t U = TileCollisionShape::UNIT;
const TileCollisionShape SHAPES[] = {{4, false, true, false, 0, {{0, 0}, {16 * U, 0}, {16 * U, 16 * U}, {0, 16 * U}}}};
const uint16_t FIRST_SHAPE[] = {0, 1, 1};
TileSet navSet("test/nav_tiles", tsImage, 16, 2, 2, TileSetTables{.shapes = SHAPES, .firstShape = FIRST_SHAPE});

using tile_cell::make;
constexpr uint16_t W = make(0), F = make(1);
// 8 x 6 tiles: a border, and a wall down the middle with a gap at the bottom.
const uint16_t WALLED[] = {
    W, W, W, W, W, W, W, W,
    W, F, F, W, F, F, F, W,
    W, F, F, W, F, F, F, W,
    W, F, F, W, F, F, F, W,
    W, F, F, F, F, F, F, W,
    W, W, W, W, W, W, W, W,
};
// The same with the gap closed.
const uint16_t SEALED[] = {
    W, W, W, W, W, W, W, W,
    W, F, F, W, F, F, F, W,
    W, F, F, W, F, F, F, W,
    W, F, F, W, F, F, F, W,
    W, F, F, W, F, F, F, W,
    W, W, W, W, W, W, W, W,
};
TileMapData walledMap("test/nav_walled", navSet, 8, 6, WALLED);
TileMapData sealedMap("test/nav_sealed", navSet, 8, 6, SEALED);

int reachedCount = 0, noPathCount = 0;
void onReached() { ++reachedCount; }
void onNoPath() { ++noPathCount; }

struct Level
{
    Node2D root;
    TileMapLayer ground;
    NavigationRegion2D region;
    CharacterBody2D enemy;
    NavigationAgent2D agent;
    SceneTree tree;

    explicit Level(bool changeable = false)
    {
        host_platform::reset();
        ground.setName("Ground");
        ground.changeableCells = changeable;
        ground.setMap(&walledMap);
        root.addChild(ground);
        region.tileMap.setPath("../Ground");
        root.addChild(region);
        enemy.shape = CollisionShape::Rect;
        enemy.halfSize = {5, 5};
        enemy.upDirection = {0, 0}; // top-down: everything is a wall
        enemy.position = {24, 24};  // tile (1, 1)
        enemy.addChild(agent);
        agent.speed = 120;
        root.addChild(enemy);
        tree.setRoot(root);
        region.tileMap.resolve(region);
        reachedCount = noPathCount = 0;
        agent.reached.connect<&onReached>();
        agent.noPath.connect<&onNoPath>();
    }

    void frames(int n)
    {
        for (int i = 0; i < n; ++i)
        {
            tree.process();
            tree.propagate();
            tree.physics().update();
        }
    }
};

} // namespace

TEST(navigation_region_reads_the_tile_map_walls)
{
    Level level;
    CHECK(level.region.hasGrid());
    const NavigationGrid &g = level.region.grid();
    CHECK(g.width() == 8 && g.height() == 6);
    CHECK(g.blocked(0, 0) && g.blocked(3, 2) && !g.blocked(3, 4) && !g.blocked(1, 1));
    CHECK(level.region.cellAt({24, 24}) == g.node(1, 1));
    // A different collision mask: the walls don't count.
    level.region.collisionMask = 2;
    level.ground.setMap(&sealedMap);
    CHECK(level.region.hasGrid() && !level.region.grid().blocked(3, 2));
}

TEST(navigation_region_sees_a_changed_map_on_the_next_search)
{
    Level level;
    NavigationRequest r;
    level.region.request(r, {24, 24}, {88, 24}); // (1, 1) to (5, 1): through the gap
    level.region.finishAll();
    CHECK(r.state == RequestState::Found);
    level.ground.setMap(&sealedMap);
    level.region.request(r, {24, 24}, {88, 24});
    level.region.finishAll();
    CHECK(r.state == RequestState::NoPath);
}

// A code-built tree doesn't exit its nodes when it is destroyed, so the region leaves the tree in
// ~Node, after its own part is gone. The second level is built where the first was, as the stack
// does between tests: a region left in the list would then link to itself.
TEST(navigation_region_destroyed_inside_a_tree_leaves_the_region_list)
{
    std::optional<Level> level;
    level.emplace();
    level.reset();
    level.emplace();

    CHECK(NavigationRegion2D::only(&level->tree) == &level->region);
}

TEST(navigation_agent_walks_around_a_wall_to_its_target)
{
    Level level;
    level.agent.setTarget({88, 24}); // the other side of the wall
    level.frames(240);
    CHECK(reachedCount == 1);
    CHECK(noPathCount == 0);
    CHECK(!level.agent.isMoving());
    CHECK((level.enemy.position - Vector2{88, 24}).length() <= level.agent.stoppingDistance + 1);
}

TEST(navigation_agent_reports_an_unreachable_target)
{
    Level level;
    level.ground.setMap(&sealedMap);
    level.agent.setTarget({88, 24});
    level.frames(10);
    CHECK(noPathCount == 1);
    CHECK(!level.agent.isMoving());
}

TEST(navigation_agent_needs_a_body)
{
    Level level;
    NavigationAgent2D loose;
    level.root.addChild(loose);
    loose.setTarget({88, 24});
    CHECK_PANICS(level.frames(1));
}

// --- Maps that change (E7a) -------------------------------------------------------------

TEST(navigation_and_collision_follow_changed_cells)
{
    Level level(true);
    CHECK(level.region.hasGrid());
    const NavigationGrid &g = level.region.grid();
    const uint32_t built = level.region.gridsBuilt();
    const uint32_t added = level.region.wallsAdded();
    level.frames(1);
    const auto blockedWay = [&] { return bool(level.tree.physics().raycast({.from = {24, 24}, .to = {88, 24}, .exclude = &level.enemy})); };
    CHECK(blockedWay());
    level.ground.setCell({3, 1}, 1); // the wall becomes floor
    CHECK(!blockedWay());
    CHECK(level.region.hasGrid() && !g.blocked(3, 1) && level.region.wallsOpened() == 1);
    level.ground.fillCells({1, 1}, 6, 4, 0);
    CHECK(level.region.hasGrid() && g.blocked(1, 1) && g.blocked(6, 4) && level.region.wallsAdded() == added + 1);
    // More changes than are listed: the whole map is read again, by the same grid.
    for (int i = 0; i < CellChanges::CAPACITY + 4; i++)
        level.ground.setCell({1 + i % 6, 1 + i / 6 % 4}, i < 24 ? 1 : 0);
    CHECK(level.region.hasGrid());
    for (int y = 0; y < 6; y++)
        for (int x = 0; x < 8; x++)
            CHECK(g.blocked(x, y) == (level.ground.cellTile({x, y}) == 0));
    CHECK(level.region.gridsBuilt() == built);
    level.ground.makeEmptyMap(10, 5); // another size at the same address
    CHECK(level.region.hasGrid() && g.width() == 10 && !g.blocked(0, 0) && level.region.gridsBuilt() == built + 1);
}

TEST(navigation_agent_finds_another_way_when_a_wall_crosses_its_path)
{
    Level level(true);
    level.agent.setTarget({88, 24});
    level.frames(10); // on its way to the gap at (3, 4)
    level.ground.setCell({3, 1}, 1);
    level.ground.setCell({3, 4}, 0); // the gap moves to the top
    level.frames(240);
    CHECK(reachedCount == 1 && noPathCount == 0);
}

TEST(navigation_agent_walled_off_sets_out_again_when_a_wall_opens)
{
    Level level(true);
    level.ground.setCell({3, 4}, 0); // no gap
    level.agent.setTarget({88, 24});
    level.frames(10);
    CHECK(noPathCount == 1 && !level.agent.isMoving());
    level.ground.setCell({7, 3}, 1); // an opening that doesn't help: tried, not told again
    level.frames(10);
    CHECK(noPathCount == 1 && !level.agent.isMoving());
    level.ground.setCell({3, 2}, 1);
    level.frames(240);
    CHECK(reachedCount == 1 && noPathCount == 1);
}

TEST(navigation_agent_stopped_by_code_stays_when_a_wall_opens)
{
    Level level(true);
    level.ground.setCell({3, 4}, 0);
    level.agent.setTarget({88, 24});
    level.frames(10);
    level.agent.stop();
    level.ground.setCell({3, 2}, 1);
    level.frames(30);
    CHECK(!level.agent.isMoving() && reachedCount == 0);
}

// Tests for E4: tiles marked `area` (they block nothing; Area2D's tilesEntered / tilesExited and
// tilesTouched; rays and casts that ask for areas; streamed maps), and ShapeCast2D.

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/navigation/navigation_region2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "duality/nodes/2d/physics/shape_cast2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/pausing.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/map_chunk_cache.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>
#include <string>

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector2 a, Vector2 b, int tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }
constexpr int PX = 4096 / 20; // positions: within 1/20 px

// 16 px tiles: 0 solid, 1 spikes (an area triangle: base along the bottom, tip in the middle of the top),
// 2 water (an area over the whole tile), 3 a solid lower half under an area upper half.
const uint16_t PALETTE[] = {31};
const uint8_t PIXELS[64] = {};
const uint16_t TICKS[] = {1};
const uint16_t IMAGE_MAP[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
const TextureData IMAGE{SpriteFormat::Bpp8, 64, 16, 1, 1, PALETTE, PIXELS, TICKS, 0, nullptr,
                        TextureKind::Background, 1, IMAGE_MAP};
Texture image = Texture::fromData("test/area_tiles_image", IMAGE);
constexpr int16_t U = TileCollisionShape::UNIT;
const TileCollisionShape SHAPES[] = {
    {4, false, true, false, 0, {{0, 0}, {16 * U, 0}, {16 * U, 16 * U}, {0, 16 * U}}},
    {3, false, false, true, 0, {{0, 16 * U}, {8 * U, 0}, {16 * U, 16 * U}}},
    {4, false, true, true, 0, {{0, 0}, {16 * U, 0}, {16 * U, 16 * U}, {0, 16 * U}}},
    {4, false, true, false, 0, {{0, 8 * U}, {16 * U, 8 * U}, {16 * U, 16 * U}, {0, 16 * U}}},
    {4, false, true, true, 0, {{0, 0}, {16 * U, 0}, {16 * U, 8 * U}, {0, 8 * U}}},
};
const uint16_t FIRST_SHAPE[] = {0, 1, 2, 3, 5};
TileSet areaSet("test/area_tiles", image, 16, 4, 4, TileSetTables{.shapes = SHAPES, .firstShape = FIRST_SHAPE});

using tile_cell::make;
constexpr uint16_t G = make(0), S = make(1), W = make(2), H = make(3);
// 8 x 4 cells.
const uint16_t CELLS[] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, S, S, 0, W, W, 0, H,
    G, G, G, G, W, W, G, G,
};
TileMapData areaMap("test/area_map", areaSet, 8, 4, CELLS);

std::string events;

class TileProbe : public Area2D
{
    DL_NODE(TileProbe, Area2D)

public:
    Node *removeOnEnter = nullptr; // for changes made by a handler
    void onEnter(TileMapLayer &layer)
    {
        events += std::string("+") + layer.name() + " ";
        if (removeOnEnter)
            removeOnEnter->removeFromParent();
    }
    void onExit(TileMapLayer &layer) { events += std::string("-") + layer.name() + " "; }
    void listen()
    {
        tilesEntered.connect<&TileProbe::onEnter>(this);
        tilesExited.connect<&TileProbe::onExit>(this);
    }
};
DL_TYPE(TileProbe, DL_METHOD(onEnter), DL_METHOD(onExit));

struct Level
{
    Node2D root;
    TileMapLayer ground;
    TileProbe probe;
    SceneTree tree;
    Level()
    {
        host_platform::reset();
        events.clear();
        ground.setName("Ground");
        ground.setMap(&areaMap);
        root.addChild(ground);
        probe.shape = CollisionShape::Rect;
        probe.halfSize = {4, 4};
        probe.mask = 1;
        probe.position = {8, 8};
        probe.listen();
        root.addChild(probe);
        tree.setRoot(root);
    }
    ~Level() { tree.unload(); }
    std::string at(Vector2 position)
    {
        probe.position = position;
        return frame();
    }
    std::string frame()
    {
        events.clear();
        tree.propagate();
        tree.physics().update();
        return events;
    }
};

} // namespace

TEST(area_tiles_are_reported_once_per_layer)
{
    Level level;
    CHECK(level.frame().empty());
    CHECK(level.at({24, 40}) == "+Ground "); // on the first spike
    CHECK(level.at({40, 40}).empty());       // the next one: the same layer
    CHECK(level.at({56, 40}) == "-Ground "); // between the spikes and the water
    CHECK(level.at({56, 60}).empty());       // over solid ground only
    CHECK(level.at({72, 40}) == "+Ground ");
    CHECK(level.at({72, 60}).empty());
    CHECK(level.at({8, 8}) == "-Ground ");
}

TEST(area_tiles_are_tested_by_their_exact_shape)
{
    Level level;
    // The spike at x 16..32 is a triangle: beside its tip the box is over the cell, clear of the spike.
    level.probe.halfSize = {2, 2};
    CHECK(level.at({19, 35}).empty());
    CHECK(level.at({24, 35}) == "+Ground ");
    // Touching doesn't count: the water's top edge is y = 32.
    CHECK(level.at({80, 30}) == "-Ground ");
    CHECK(level.at({80, 30.5}) == "+Ground ");
    // Round, turned, and polygon areas.
    level.probe.shape = CollisionShape::Circle;
    level.probe.radius = 6;
    CHECK(level.at({80, 26}) == "-Ground ");
    CHECK(level.at({80, 27}) == "+Ground ");
    level.probe.shape = CollisionShape::Rect;
    level.probe.halfSize = {10, 1};
    CHECK(level.at({80, 24}) == "-Ground ");
    level.probe.rotation = 8192;
    CHECK(level.at({80, 24}) == "+Ground ");
}

TEST(tiles_touched_lists_the_cells)
{
    Level level;
    level.probe.halfSize = {15, 7}; // x 65..95, y 41..55: four cells of water
    level.at({80, 48});
    MapCell cells[8];
    CHECK(level.probe.tilesTouched(level.ground, cells, 8) == 4);
    CHECK(cells[0] == (MapCell{4, 2}) && cells[1] == (MapCell{5, 2}) && cells[2] == (MapCell{4, 3}) &&
          cells[3] == (MapCell{5, 3}));
    cells[2] = {-1, -1};
    CHECK(level.probe.tilesTouched(level.ground, cells, 2) == 4); // all counted, two written
    CHECK(cells[2] == (MapCell{-1, -1}));
    level.probe.mask = 2;
    CHECK(level.probe.tilesTouched(level.ground, cells, 8) == 0);
}

TEST(area_tiles_follow_layers_masks_and_connections)
{
    Level level;
    CHECK(level.at({72, 40}) == "+Ground ");
    level.ground.collisionLayer = 2;
    CHECK(level.frame() == "-Ground ");
    level.probe.mask = 3;
    CHECK(level.frame() == "+Ground ");
    level.ground.collisionEnabled = false;
    CHECK(level.frame() == "-Ground ");
    level.ground.collisionEnabled = true;
    level.frame();
    // With nothing connected the area isn't looked at; connected again, it is told anew.
    level.probe.tilesEntered.disconnectAll();
    level.probe.tilesExited.disconnectAll();
    CHECK(!(level.frame(), level.tree.physics().isOverlapping(level.probe)));
    level.probe.listen();
    CHECK(level.frame() == "+Ground ");
}

TEST(a_layer_leaving_the_tree_tells_its_areas)
{
    Level level;
    TileMapLayer first, last; // the three layers are registered in the order Ground, First, Last
    first.setName("First");
    last.setName("Last");
    first.setMap(&areaMap);
    last.setMap(&areaMap);
    level.root.addChild(first);
    level.root.addChild(last);
    CHECK(level.at({72, 40}) == "+Ground +First +Last ");
    events.clear();
    first.removeFromParent();
    CHECK(events == "-First ");
    CHECK(level.frame().empty()); // Last took First's place in the list, and stays touched
    CHECK(level.at({8, 8}) == "-Ground -Last ");
    // The area itself leaving is told nothing, and starts over when it comes back.
    level.at({72, 40});
    events.clear();
    level.probe.removeFromParent();
    CHECK(events.empty());
    level.root.addChild(level.probe);
    CHECK(level.frame() == "+Ground +Last ");
    // A handler that takes a later layer away: that layer is never reported.
    level.at({8, 8});
    level.probe.removeOnEnter = &last;
    CHECK(level.at({72, 40}) == "+Ground ");
}

TEST(a_paused_area_hears_of_tiles_when_it_runs_again)
{
    Level level;
    CHECK(level.at({72, 40}) == "+Ground ");
    pausing::setPaused(true);
    pausing::beginFrame();
    CHECK(level.at({8, 8}).empty());
    pausing::setPaused(false);
    pausing::beginFrame();
    CHECK(level.frame() == "-Ground ");
}

TEST(area_tiles_block_nothing)
{
    Level level;
    CharacterBody2D body;
    body.shape = CollisionShape::Rect;
    body.halfSize = {4, 4};
    body.position = {24, 20};
    level.root.addChild(body);
    // Through the spike to the ground under it (y = 48).
    KinematicCollision2D c = body.moveAndCollide({0, 60});
    CHECK(c && c.mapCell == (MapCell{1, 3}) && near(body.position, {24, 44}, PX));
    // A tile with both: the solid lower half stops it, at y = 40.
    body.position = {120, 20};
    c = body.moveAndCollide({0, 60});
    CHECK(c && c.mapCell == (MapCell{7, 2}) && near(body.position, {120, 36}, PX));

    // A ray passes too, unless it asks for areas; then without bodies it sees only them.
    RayCast2D ray;
    ray.position = {72, 8};
    ray.targetPosition = {0, 100};
    level.root.addChild(ray);
    level.frame();
    CHECK(!ray.isColliding());
    ray.collideWithAreas = true;
    ray.forceRaycastUpdate();
    CHECK(ray.collider() == &level.ground && near(ray.collisionPoint(), {72, 32}, PX));
    ray.collideWithBodies = false;
    ray.position = {8, 8}; // over solid ground
    ray.forceRaycastUpdate();
    CHECK(!ray.isColliding());
}

TEST(area_tiles_dont_block_paths)
{
    Level level;
    NavigationRegion2D region;
    region.tileMap.setPath("../Ground");
    level.root.addChild(region);
    region.tileMap.resolve(region);
    level.frame();
    CHECK(region.hasGrid());
    CHECK(!region.grid().blocked(1, 2) && !region.grid().blocked(4, 3)); // spikes, water
    CHECK(region.grid().blocked(0, 3) && region.grid().blocked(7, 2));   // ground, and the tile with both
}

namespace {
int chunkReads = 0;
bool readWater(uint32_t, void *to, int bytes) // every cell water
{
    chunkReads++;
    for (int i = 0; i < bytes / 2; i++)
        std::memcpy(static_cast<char *>(to) + i * 2, &W, 2);
    return true;
}
} // namespace

TEST(areas_never_read_a_streamed_map_from_the_card)
{
    Level level;
    MapChunkCache &cache = MapChunkCache::instance();
    cache.clear();
    cache.setReader(readWater);
    static uint8_t slots[4];
    std::memset(slots, 0, sizeof slots);
    TileMapData lake("test/area_lake", areaSet, 128, 32, 0u, slots);
    level.ground.setMap(&lake);
    chunkReads = 0;
    CHECK(level.at({700, 100}).empty() && chunkReads == 0); // cell (43, 6), in chunk 1: not loaded
    lake.cell(40, 0);                                       // the camera came near
    CHECK(chunkReads == 1);
    CHECK(level.frame() == "+Ground ");
    cache.forget(lake); // and went away: the last answer stands
    CHECK(level.frame().empty() && chunkReads == 1);
    level.ground.setMap(&areaMap);
    cache.clear();
}

// --- ShapeCast2D ------------------------------------------------------------------------------

TEST(shape_cast_sees_what_a_ray_misses)
{
    Level level;
    // A gap in a floor: two blocks with x 40..60 open between them, their tops at y = 100 (above no tiles).
    StaticBody2D left, right;
    for (StaticBody2D *b : {&left, &right})
    {
        b->shape = CollisionShape::Rect;
        b->halfSize = {20, 10};
    }
    left.position = {220, 110};
    right.position = {280, 110};
    level.root.addChild(left);
    level.root.addChild(right);
    Node2D foot;
    foot.position = {250, 60};
    level.root.addChild(foot);
    RayCast2D ray;
    ray.targetPosition = {0, 80};
    foot.addChild(ray);
    ShapeCast2D cast;
    cast.shape = CollisionShape::Rect;
    cast.halfSize = {12, 4};
    cast.targetPosition = {0, 80};
    foot.addChild(cast);
    level.frame();
    CHECK(!ray.isColliding());
    CHECK(cast.isColliding() && cast.collider() == &left);
    CHECK(near(cast.hitPosition(), {250, 96}, PX));
    CHECK(near(cast.hitFraction(), 0.45, 16) && cast.collisionNormal() == (Vector2{0, -1}));

    // Kept for the frame; asked again, a narrow one falls through and says where it ends.
    cast.halfSize = {8, 4};
    CHECK(cast.isColliding());
    cast.forceShapecastUpdate();
    CHECK(!cast.isColliding() && !cast.collider() && cast.hitFraction() == 1);
    CHECK(near(cast.hitPosition(), {250, 140}, PX));

    // It turns with its parent: now pointing left, over the blocks.
    cast.halfSize = {12, 4};
    foot.rotation = 8192;
    level.frame();
    CHECK(!cast.isColliding() && near(cast.hitPosition(), {170, 60}, PX));
}

TEST(shape_cast_picks_kinds_layers_and_skips_its_parent)
{
    Level level;
    CharacterBody2D owner;
    owner.position = {200, 200};
    level.root.addChild(owner);
    ShapeCast2D cast;
    cast.radius = 4;
    cast.targetPosition = {100, 0};
    owner.addChild(cast);
    Area2D zone;
    zone.position = {250, 200};
    level.root.addChild(zone);
    level.frame();
    CHECK(!cast.isColliding()); // not the owner around it, and areas aren't asked for
    cast.collideWithAreas = true;
    cast.forceShapecastUpdate();
    CHECK(cast.collider() == &zone && near(cast.hitPosition(), {238, 200}, PX));
    cast.mask = 2;
    cast.forceShapecastUpdate();
    CHECK(!cast.isColliding());
    cast.mask = 1;
    cast.enabled = false;
    cast.forceShapecastUpdate();
    CHECK(!cast.isColliding() && cast.hitFraction() == 1);
    // Tiles: spikes only when areas are asked for.
    cast.enabled = true;
    cast.excludeParent = true;
    owner.position = {24, 20};
    cast.targetPosition = {0, 40};
    level.frame();
    CHECK(cast.collider() == &level.ground && cast.colliderMapCell() == (MapCell{1, 2}));
    cast.collideWithAreas = false;
    cast.forceShapecastUpdate();
    CHECK(cast.colliderMapCell() == (MapCell{1, 3}));
    // A shape that can't move, and a polygon with no points: nothing, without stopping the game.
    cast.shape = CollisionShape::WorldBoundary;
    cast.forceShapecastUpdate();
    CHECK(!cast.isColliding());
    cast.shape = CollisionShape::Polygon;
    cast.forceShapecastUpdate();
    CHECK(!cast.isColliding());
}

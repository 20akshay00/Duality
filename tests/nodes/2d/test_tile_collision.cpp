// Tests for 13d: convex shapes on bodies (rotated rectangles, polygons, capsules),
// one-way shapes, CharacterBody2D on slopes (stop on slope, floor snap), and
// collision with a TileMapLayer's tiles (shapes per tile, flips, one-way planks). Area tiles
// and shape casts: test_area_tiles.cpp.

#include "duality/nodes/2d/canvas/tile_map_layer.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/physics_body2d.h"
#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"
#include "tests/host_platform.h"

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector2 a, Vector2 b, int tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }
constexpr int PX = 4096 / 20;  // positions: within 1/20 px
constexpr int N = 4096 / 100;  // normals: within 0.01
constexpr fx12 R = fx12::fromRaw(2896); // 1 / sqrt(2)

// --- A tile set of 16 px tiles: 0 a full box, 1 a one-way plank (top 6 px), 2 a
// slope rising to the right (the triangle under the diagonal), 3 nothing solid.
const uint16_t TS_PALETTE[] = {31};
const uint8_t TS_PIXELS[64] = {};
const uint16_t TS_TICKS[] = {1};
const uint16_t TS_MAP[] = {1, 1, 1, 1, 1, 1, 1, 1, // 4 tiles of 2 x 2 cells, all the same pixels
                           1, 1, 1, 1, 1, 1, 1, 1};
const TextureData TS_DATA{SpriteFormat::Bpp8, 64, 16, 1, 1, TS_PALETTE, TS_PIXELS, TS_TICKS, 0, nullptr,
                          TextureKind::Background, 1, TS_MAP};
Texture tsImage = Texture::fromData("test/collision_tiles_image", TS_DATA);

constexpr int16_t U = TileCollisionShape::UNIT;
const TileCollisionShape SHAPES[] = {
    {4, false, true, false, 0, {{0, 0}, {16 * U, 0}, {16 * U, 16 * U}, {0, 16 * U}}},          // tile 0
    {4, true, true, false, 0, {{0, 0}, {16 * U, 0}, {16 * U, 6 * U}, {0, 6 * U}}},             // tile 1, one-way
    {3, false, false, false, 0, {{0, 16 * U}, {16 * U, 0}, {16 * U, 16 * U}}},                 // tile 2
};
const uint16_t FIRST_SHAPE[] = {0, 1, 2, 3, 3};
TileSet collisionSet("test/collision_tiles", tsImage, 16, 4, 4,
                     TileSetTables{.shapes = SHAPES, .firstShape = FIRST_SHAPE});

using tile_cell::make;
// An 8 x 4 map (128 x 64 px): a floor along the bottom row; a slope up at x = 3 onto
// a raised box at x = 4; the same slope flipped (down) at x = 5; a one-way plank at
// (1, 1).
//   row 0:  .  .  .  .  .  .  .  .
//   row 1:  .  P  .  .  .  .  .  .
//   row 2:  .  .  .  /  #  \  .  .
//   row 3:  #  #  #  #  #  #  #  #
const uint16_t CELLS[] = {
    0, 0,       0, 0,       0,       0,             0, 0,
    0, make(1), 0, 0,       0,       0,             0, 0,
    0, 0,       0, make(2), make(0), make(2, true), 0, 0,
    make(0), make(0), make(0), make(0), make(0), make(0), make(0), make(0),
};
TileMapData collisionMap("test/collision_map", collisionSet, 8, 4, CELLS);

struct Level
{
    Node2D root;
    TileMapLayer ground;
    SceneTree tree;
    Level()
    {
        host_platform::reset();
        ground.setMap(&collisionMap);
        root.addChild(ground);
        tree.setRoot(root);
    }
};

void setConcavePolygon()
{
    StaticBody2D bad;
    const Vector2 dent[4] = {{0, 0}, {10, 0}, {5, 2}, {5, 10}};
    bad.setPolygon(dent, 4);
}

} // namespace

TEST(tiles_stop_a_falling_body_and_name_the_cell)
{
    Level level;
    CharacterBody2D b;
    b.shape = CollisionShape::Rect;
    b.halfSize = {4, 4};
    b.position = {8, 20}; // above the floor's first cell (its top at y = 48)
    level.root.addChild(b);
    KinematicCollision2D c = b.moveAndCollide({0, 40});
    CHECK(c && c.collider == &level.ground && c.mapCell == (MapCell{0, 3}));
    CHECK(c.normal == (Vector2{0, -1}) && near(b.position, {8, 44}, PX));

    // Sliding along the floor across tile seams: no catch at x = 16 or 32.
    b.velocity = {20, 0};
    CHECK(!b.moveAndCollide({20, 0}, true));
    // Into the slope's foot (x = 48 at the bottom): blocked by the slope, which
    // faces up-left, not by a wall.
    KinematicCollision2D slope = b.moveAndCollide({40, 0});
    CHECK(slope && slope.mapCell == (MapCell{3, 2}) && near(slope.normal, Vector2{-R, -R}, N));

    // Flipped cells flip their shapes: the slope at x = 5 falls to the right, so from
    // the right its face points up-right.
    CharacterBody2D right;
    right.shape = CollisionShape::Circle;
    right.radius = 2;
    right.position = {124, 46}; // resting on the floor at the far right
    level.root.addChild(right);
    KinematicCollision2D c2 = right.moveAndCollide({-40, 0});
    CHECK(c2 && c2.mapCell == (MapCell{5, 2}) && near(c2.normal, Vector2{R, -R}, N));
}

TEST(one_way_planks_hold_from_above_only)
{
    Level level;
    CharacterBody2D b;
    b.shape = CollisionShape::Rect;
    b.halfSize = {3, 3};
    // From below (the plank is y 16..22 in cell (1, 1)): passes through.
    b.position = {24, 40};
    level.root.addChild(b);
    CHECK(!b.moveAndCollide({0, -30}, true));
    // From above: lands on its top, y = 16.
    b.position = {24, 4};
    KinematicCollision2D c = b.moveAndCollide({0, 20});
    CHECK(c && c.mapCell == (MapCell{1, 1}) && near(b.position, {24, 13}, PX));
    // Standing on it: still held (touching counts as above).
    CHECK(b.moveAndCollide({0, 2}, true));
    // Halfway in (jumping up through it and falling back before clearing it): passes.
    b.position = {24, 18};
    CHECK(!b.moveAndCollide({0, 4}, true));
}

TEST(character_stands_on_slopes_and_follows_them_down)
{
    Level level;
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 4;
    level.root.addChild(b);
    // Dropped onto the slope at x = 56 (its surface at y = 40 there): gravity alone
    // doesn't slide it down.
    b.position = {56, 20};
    for (int frame = 0; frame < 30; frame++)
    {
        b.velocity.y += fx12::fromRaw(1024); // 0.25 px per frame per frame
        b.moveAndSlide();
    }
    CHECK(b.isOnFloor() && near(b.floorNormal(), Vector2{-R, -R}, N));
    const Vector2 rest = b.position;
    for (int frame = 0; frame < 30; frame++)
    {
        b.velocity.y += fx12::fromRaw(1024);
        b.moveAndSlide();
    }
    CHECK(near(b.position, rest, PX)); // still there
    CHECK(b.velocity == Vector2{});

    // Without floorStopOnSlope it slides down.
    b.floorStopOnSlope = false;
    for (int frame = 0; frame < 10; frame++)
    {
        b.velocity.y += fx12::fromRaw(1024);
        b.moveAndSlide();
    }
    CHECK(b.position.x < rest.x - 1);

    // Walking down the flipped slope (x = 80..96, falling to the right) at 2 px per
    // frame: with a snap of 4 px it stays on the floor all the way.
    b.floorStopOnSlope = true;
    b.floorSnapLength = 4;
    b.position = {76, 28}; // on the raised box's top (y = 32)
    b.velocity = {};
    b.moveAndSlide();
    b.velocity.y += fx12::fromRaw(1024);
    b.moveAndSlide();
    CHECK(b.isOnFloor());
    int airborne = 0;
    for (int frame = 0; frame < 12; frame++)
    {
        b.velocity = {2, b.velocity.y + fx12::fromRaw(1024)};
        b.moveAndSlide();
        airborne += !b.isOnFloor();
    }
    CHECK(airborne == 0 && b.position.x > 96);
}

TEST(raycasts_hit_tiles)
{
    Level level;
    PhysicsServer &server = level.tree.physics();
    RayQuery q;
    q.from = {40, 0};
    q.to = {40, 100};
    PhysicsHit hit = server.raycast(q);
    CHECK(hit && hit.collider == &level.ground && hit.mapCell == (MapCell{2, 3}) && near(hit.point, {40, 48}, PX));
    // Down onto the slope at x = 52: its surface there is y = 44.
    q.from = {52, 0};
    q.to = {52, 100};
    hit = server.raycast(q);
    CHECK(hit && hit.mapCell == (MapCell{3, 2}) && near(hit.point, {52, 44}, PX));
    // A layer whose collision is off, or a mask without its layer: nothing.
    level.ground.collisionEnabled = false;
    CHECK(!server.raycast(q));
    level.ground.collisionEnabled = true;
    q.mask = 2;
    CHECK(!server.raycast(q));
}

TEST(rotated_rectangles_polygons_and_capsules_collide)
{
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    // A square of half size 10 turned 45 degrees at (50, 0): a diamond reaching
    // x = 50 - 14.14 on its left.
    StaticBody2D diamond;
    diamond.shape = CollisionShape::Rect;
    diamond.halfSize = {10, 10};
    diamond.position = {50, 0};
    diamond.rotation = 4096; // 45 degrees
    root.addChild(diamond);
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 2;
    root.addChild(b);
    KinematicCollision2D c = b.moveAndCollide({60, 0});
    CHECK(c && c.collider == &diamond);
    CHECK(near(b.position.x, fx12::fromRaw(int32_t(4096 * (50 - 14.142 - 2))), 64)); // the corner, then the radius
    // A body moving down onto the diamond's upper-left face gets that face's normal.
    b.position = {40, -30};
    c = b.moveAndCollide({0, 40});
    CHECK(c && near(c.normal, Vector2{-R, -R}, N));

    // A polygon (a ramp) in code; and a capsule falling onto it.
    StaticBody2D ramp;
    ramp.shape = CollisionShape::Polygon;
    const Vector2 points[3] = {{0, 0}, {40, -20}, {40, 0}}; // rises to the right, any order
    ramp.setPolygon(points, 3);
    ramp.position = {200, 100};
    root.addChild(ramp);
    CharacterBody2D capsule;
    capsule.shape = CollisionShape::Capsule;
    capsule.radius = 3;
    capsule.height = 16; // its lowest point 8 px below its centre
    capsule.position = {240, 50};
    root.addChild(capsule);
    c = capsule.moveAndCollide({0, 60});
    CHECK(c && c.collider == &ramp);
    // The ramp's top at x = 240 is y = 80; the capsule's bottom circle (centre 5 px
    // below the node, radius 3) touches the slope just left of the corner there.
    CHECK(capsule.position.y < 80 - 7 && capsule.position.y > 80 - 9);
    CHECK_PANICS(setConcavePolygon());

    // Overlaps (areas) use the outlines too.
    Area2D zone;
    zone.shape = CollisionShape::Circle;
    zone.radius = 2;
    zone.position = {36, 0}; // 0.14 px left of the diamond's corner, radius 2: overlapping
    zone.mask = 1;
    root.addChild(zone);
    tree.propagate();
    CHECK(zone.overlaps(diamond));
    zone.position = {33, 0};
    tree.propagate();
    CHECK(!zone.overlaps(diamond));
}

TEST(one_way_bodies)
{
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    StaticBody2D platform; // y 0..8, open side up
    platform.shape = CollisionShape::Rect;
    platform.halfSize = {40, 4};
    platform.position = {0, 4};
    platform.oneWay = true;
    root.addChild(platform);
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 4;
    b.position = {0, 30};
    root.addChild(b);
    CHECK(!b.moveAndCollide({0, -40}, true)); // up through it
    b.position = {0, -20};
    CHECK(b.moveAndCollide({0, 40}) && near(b.position, {0, -4}, PX)); // down onto it
    CHECK(!b.moveAndCollide({20, 0}, true)); // sideways along it: free
    // Turned upside down (rotation 180 degrees), it holds from below instead.
    platform.rotation = 16384;
    tree.physics().update(); // the frame's pass: the server sees it turned
    b.position = {0, 30};
    CHECK(b.moveAndCollide({0, -40}, true));
}

// A hill like the platformer's: two slope cells up to a raised top, solid under them.
//   row 1:  .  .  /  #  #  #
//   row 2:  .  /  #  #  #  #
//   row 3:  #  #  #  #  #  #
const uint16_t HILL[] = {
    0, 0, 0, 0, 0, 0,
    0, 0, make(2), make(0), make(0), make(0),
    0, make(2), make(0), make(0), make(0), make(0),
    make(0), make(0), make(0), make(0), make(0), make(0),
};
TileMapData hillMap("test/hill_map", collisionSet, 6, 4, HILL);

TEST(character_walks_up_slopes_onto_the_top)
{
    // Up two slope cells (a seam between them where the rounding of the 45-degree
    // normal once stopped a slide dead) and onto the flat top, never leaving the
    // floor: on the floor the game keeps only one frame of gravity, so the climb
    // doesn't carry it up off the top of the slope like a ramp.
    Level level;
    level.ground.setMap(&hillMap);
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 7;
    b.floorSnapLength = 4;
    b.position = {4, 41};
    level.root.addChild(b);
    int airborne = 0;
    for (int frame = 0; frame < 60; frame++)
    {
        const fx12 gravity = fx12::fromRaw(1024);
        b.velocity = {2, b.isOnFloor() ? gravity : b.velocity.y + gravity};
        b.moveAndSlide();
        airborne += frame > 0 && !b.isOnFloor();
    }
    CHECK(airborne == 0);
    CHECK(b.position.x > 60 && near(b.position.y, 16 - 7, PX)); // on the top (y = 16)
}

// --- F7: rotated rectangles as ramps and as things that turn every frame ---------------------------

TEST(character_walks_up_a_rotated_rectangle)
{
    // The platformer's ramp: 96 x 8, turned 22.62 degrees anticlockwise on screen (rising to the
    // right). Its top runs through q = centre - 4 * (sin, cos) along (cos, -sin); up is (-sin, -cos).
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    StaticBody2D ramp;
    ramp.shape = CollisionShape::Rect;
    ramp.halfSize = {48, 4};
    ramp.rotation = -2059; // binary radians: -22.62 degrees
    root.addChild(ramp);
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 7;
    b.floorSnapLength = 4;
    b.position = {-32, 0}; // 1.4 px above the slope
    root.addChild(b);
    tree.propagate();
    tree.physics().update();
    const Vector2 up{fx12::fromRaw(-1575), fx12::fromRaw(-3781)}; // (-0.3846, -0.9231)
    const Vector2 q{fx12::fromRaw(-6302), fx12::fromRaw(-15124)};  // (-1.54, -3.69)
    int airborne = 0;
    for (int frame = 0; frame < 25; frame++)
    {
        const fx12 gravity = fx12::fromRaw(1024);
        b.velocity = {2, b.isOnFloor() ? gravity : b.velocity.y + gravity};
        b.moveAndSlide();
        airborne += frame > 1 && !b.isOnFloor(); // frame 0 or 1 lands
    }
    CHECK(airborne == 0);
    CHECK(near(b.floorNormal(), up, N));
    CHECK(b.position.x > 5); // most of the way up: 37 px along, of 81 before the top end
    // Its centre is the radius above the slope's top line.
    CHECK(near(up.dot(b.position - q), 7, 4096 / 8));
}

namespace {
std::string turningEvents;
void onTurningIn(PhysicsBody2D &) { turningEvents += "in "; }
void onTurningOut(PhysicsBody2D &) { turningEvents += "out "; }
} // namespace

TEST(turning_shapes_block_and_overlap_each_frame)
{
    // A bar 64 x 6 turned a little every frame: each pass sees its new outline.
    Node2D root;
    SceneTree tree;
    tree.setRoot(root);
    StaticBody2D bar;
    bar.shape = CollisionShape::Rect;
    bar.halfSize = {32, 3};
    root.addChild(bar);
    CharacterBody2D b;
    b.shape = CollisionShape::Circle;
    b.radius = 2;
    b.position = {-20, -10};
    root.addChild(b);
    tree.propagate();
    tree.physics().update();
    CHECK(!b.moveAndCollide({40, 0}, true)); // above the flat bar: free
    bar.rotation = 8192;                     // upright now
    tree.propagate();
    tree.physics().update();
    KinematicCollision2D c = b.moveAndCollide({40, 0}, true);
    CHECK(c && c.collider == &bar && near(c.normal, Vector2{-1, 0}, N) && near(c.travel.x, 15, PX));

    // As an area turning a full circle in 64 frames, it sweeps over a body 20 px above its centre
    // twice: once with each end.
    turningEvents.clear();
    Area2D blade;
    blade.shape = CollisionShape::Rect;
    blade.halfSize = {32, 3};
    blade.mask = 1;
    blade.position = {200, 0};
    root.addChild(blade);
    CharacterBody2D still;
    still.shape = CollisionShape::Circle;
    still.radius = 2;
    still.position = {200, -20};
    root.addChild(still);
    blade.bodyEntered.connect<&onTurningIn>();
    blade.bodyExited.connect<&onTurningOut>();
    for (int frame = 0; frame < 64; frame++)
    {
        blade.rotation += 512;
        tree.propagate();
        tree.physics().update();
    }
    CHECK(turningEvents == "in out in out ");
}

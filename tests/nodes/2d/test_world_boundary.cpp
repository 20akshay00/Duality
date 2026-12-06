// Tests for the world boundary shape (an infinite line, solid beyond it): casts
// worked out by hand, slopes as floors or walls, rays, overlaps, and its rules.

#include "duality/core/math/geometry/point_cast.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/physics_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector2 a, Vector2 b, int tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }
constexpr int PX = 4096 / 20;
constexpr int DEG30 = 2731, DEG60 = 5461; // binary radians (32768 = full turn)

void boundary(CollisionObject2D &o, Vector2 at, int rotation)
{
    o.shape = CollisionShape::WorldBoundary;
    o.position = at;
    o.rotation = rotation;
}

} // namespace

TEST(half_plane_casts)
{
    // A floor through (0, 100), normal up. A circle of radius 4 falling from (0, 0)
    // touches it when its centre is at 96: t = 96 / 200.
    const HalfPlane floor{{0, 100}, {0, -1}};
    CastHit hit;
    CHECK(castPointHalfPlane({0, 0}, {0, 200}, 4, floor, hit));
    CHECK(near(hit.t, fx12::fromRaw(1966), 2) && hit.normal == (Vector2{0, -1})); // 0.48 * 4096 = 1966.1
    CHECK(!castPointHalfPlane({0, 0}, {0, 50}, 4, floor, hit));  // stops short
    CHECK(!castPointHalfPlane({0, 0}, {0, -50}, 4, floor, hit)); // moves away
    CHECK(!castPointHalfPlane({0, 96}, {30, 0}, 4, floor, hit)); // resting on it, moving along: free
    CHECK(castPointHalfPlane({0, 96}, {30, 1}, 4, floor, hit) && hit.t == 0);
    CHECK(!castPointHalfPlane({0, 98}, {0, 5}, 4, floor, hit, StartInside::Ignore));
}

TEST(boundary_follows_rotation_and_stops_shapes)
{
    // A slope: the floor's normal turned 30 degrees clockwise, (sin 30, -cos 30).
    Node2D root;
    StaticBody2D slope;
    CharacterBody2D box;
    boundary(slope, {0, 50}, DEG30);
    box.shape = CollisionShape::Rect;
    box.halfSize = {10, 4};
    root.addChild(slope);
    root.addChild(box);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(near(slope.worldShape().up, {fx12::fromRaw(2048), fx12::fromRaw(-3547)}, 8));

    // The box reaches 0.5 * 10 + 0.866 * 4 = 8.46 towards it; the gap from (0, 0) is
    // 0.866 * 50 - 8.46 = 34.84; falling 100 closes it at 86.6 a unit: t = 0.4023.
    KinematicCollision2D c = box.moveAndCollide({0, 100});
    CHECK(c && c.collider == &slope);
    CHECK(near(box.position, {0, fx12::fromRaw(164795)}, PX)); // 40.23 px down
}

TEST(gentle_slopes_are_floors_steep_ones_walls)
{
    for (int angle : {DEG30, DEG60})
    {
        Node2D root;
        StaticBody2D ground;
        CharacterBody2D b;
        boundary(ground, {0, 20}, angle);
        b.radius = 4;
        root.addChild(ground);
        root.addChild(b);
        SceneTree tree;
        tree.setRoot(root);

        for (int frame = 0; frame < 30; frame++)
        {
            b.velocity.y += 1; // gravity
            b.moveAndSlide();
            // Never across the line (allowing rounding).
            CHECK(halfPlaneGap(b.position, 4, {{0, 20}, ground.worldShape().up}) > fx12::fromRaw(-64));
        }
        CHECK(angle == DEG30 ? b.isOnFloor() && !b.isOnWall() : b.isOnWall() && !b.isOnFloor());
    }
}

TEST(rays_and_overlaps_meet_boundaries)
{
    Node2D root;
    StaticBody2D floor, other;
    Area2D probe;
    boundary(floor, {0, 100}, 0);
    boundary(other, {0, 100}, 0);
    probe.radius = 5;
    probe.position = {0, 97};
    probe.mask = 1;
    root.addChild(floor);
    root.addChild(probe);
    SceneTree tree;
    tree.setRoot(root);

    PhysicsHit hit = tree.physics().raycast({{30, 0}, {30, 300}});
    CHECK(hit && hit.collider == &floor && near(hit.point, {30, 100}, PX));
    CHECK(probe.overlaps(floor));  // reaches 2 px across
    probe.position = {0, 94};
    CHECK(!probe.overlaps(floor)); // 1 px short
    CHECK(!floor.overlaps(other)); // two boundaries never collide

    floor.removeFromParent();
    root.addChild(floor);
    CharacterBody2D mover;
    boundary(mover, {0, 0}, 0);
    root.addChild(mover);
    CHECK_PANICS(mover.moveAndCollide({1, 0})); // a boundary can't move
}

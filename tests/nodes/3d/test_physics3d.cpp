// Tests for 3D collision nodes: moveAndCollide against boxes, spheres and a world boundary, capsules,
// raycasts and RayCast3D, Area3D's signals, layers.

#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/physics_body3d.h"
#include "duality/nodes/3d/physics/ray_cast3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector3 a, Vector3 b, int tolerance)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
constexpr int MM = 4096 / 500; // positions: within 2 mm
constexpr int N = 4096 / 100;  // normals: within 0.01

void box(CollisionObject3D &o, Vector3 at, Vector3 half)
{
    o.shape = CollisionShape3D::Box;
    o.position = at;
    o.halfSize = half;
}

void ball(CollisionObject3D &o, Vector3 at, fx12 radius)
{
    o.shape = CollisionShape3D::Sphere;
    o.position = at;
    o.radius = radius;
}

} // namespace

TEST(move_and_collide_3d_stops_at_a_box)
{
    Node3D root;
    PhysicsBody3D b;
    StaticBody3D wall;
    ball(b, {0, 0, 0}, 0.5);
    box(wall, {3, 0, 0}, {0.5, 2, 2}); // its face at x = 2.5
    root.addChild(b);
    root.addChild(wall);
    SceneTree tree;
    tree.setRoot(root);

    KinematicCollision3D c = b.moveAndCollide({4, 0, 0});
    CHECK(c && c.collider == &wall);
    CHECK(near(c.normal, Vector3{-1, 0, 0}, N));
    CHECK(near(b.position, {2, 0, 0}, MM));
    CHECK(near(c.travel + c.remainder, {4, 0, 0}, 1));
    CHECK(near(c.position, {2.5, 0, 0}, MM));
    // Touching it now: moving away or along is free.
    CHECK(!b.moveAndCollide({-1, 0, 0}, true));
    CHECK(!b.moveAndCollide({0, 1, 1}, true));
    CHECK(b.moveAndCollide({1, 0, 0}, true));
}

TEST(move_and_collide_3d_follows_a_turned_box)
{
    // A box turned 45 degrees about y: its corner edge points at the ball along x, at x = 3 - 0.7071.
    Node3D root;
    PhysicsBody3D b;
    StaticBody3D crate;
    ball(b, {0, 0, 0}, 0.5);
    box(crate, {3, 0, 0}, {0.5, 0.5, 0.5});
    crate.rotation = EulerAngles{0, 4096, 0}; // an eighth of a turn
    root.addChild(b);
    root.addChild(crate);
    SceneTree tree;
    tree.setRoot(root);
    KinematicCollision3D c = b.moveAndCollide({4, 0, 0});
    CHECK(c && c.collider == &crate);
    CHECK(near(b.position, {fx12(3 - 0.70711 - 0.5), 0, 0}, MM));
    CHECK(near(c.normal, Vector3{-1, 0, 0}, N)); // straight back off the edge
}

TEST(capsule_lands_on_a_world_boundary_and_slides)
{
    Node3D root;
    PhysicsBody3D player;
    StaticBody3D floor;
    player.shape = CollisionShape3D::Capsule;
    player.radius = 0.5;
    player.height = 2; // its lowest point 1 m under its centre
    player.position = {0, 3, 0};
    floor.shape = CollisionShape3D::WorldBoundary;
    root.addChild(player);
    root.addChild(floor);
    SceneTree tree;
    tree.setRoot(root);

    KinematicCollision3D c = player.moveAndCollide({0, -4, 0});
    CHECK(c && c.collider == &floor && near(c.normal, Vector3::UP, N));
    CHECK(near(player.position, {0, 1, 0}, MM));
    CHECK(near(c.position, {0, 0, 0}, MM));
    CHECK(!player.moveAndCollide({2, 0, -1})); // walking along the floor
    CHECK(near(player.position, {2, 1, -1}, MM));
}

TEST(capsule_meets_a_sphere_with_its_side)
{
    // A capsule standing at the origin (axis from y = -0.5 to 0.5, radius 0.5) moving along x towards a
    // ball of 0.5 at (3, 0.2, 0): side against ball, centres 1 m apart at the contact: x = 2.
    Node3D root;
    PhysicsBody3D player;
    StaticBody3D rock;
    player.shape = CollisionShape3D::Capsule;
    ball(rock, {3, 0.2, 0}, 0.5);
    root.addChild(player);
    root.addChild(rock);
    SceneTree tree;
    tree.setRoot(root);
    KinematicCollision3D c = player.moveAndCollide({3, 0, 0});
    CHECK(c && c.collider == &rock && near(c.normal, Vector3{-1, 0, 0}, N));
    CHECK(near(player.position, {2, 0, 0}, MM));
}

TEST(character_3d_lands_runs_and_slides_along_a_wall)
{
    // A capsule (radius 0.5, height 2) over a floor, a wall whose face is at x = 2.
    Node3D root;
    CharacterBody3D player;
    StaticBody3D floor, wall;
    player.position = {0, 1.5, 0};
    player.height = 2;
    floor.shape = CollisionShape3D::WorldBoundary;
    box(wall, {3, 0, 0}, {1, 4, 4});
    root.addChild(player);
    root.addChild(floor);
    root.addChild(wall);
    SceneTree tree;
    tree.setRoot(root);

    player.velocity = {0, -1, 0};
    CHECK(player.moveAndSlide());
    CHECK(player.isOnFloor() && !player.isOnWall() && !player.isOnCeiling());
    CHECK(near(player.floorNormal(), Vector3::UP, N));
    CHECK(player.velocity == Vector3{}); // straight down: stopped
    CHECK(near(player.position, {0, 1, 0}, MM));

    // Running diagonally into the wall: blocked in x, slides on in z.
    player.velocity = {2, 0, 1};
    CHECK(player.moveAndSlide());
    CHECK(player.isOnWall() && player.slideCollisionCount() == 1);
    CHECK(player.slideCollision(0).collider == &wall);
    CHECK(near(player.position, {1.5, 1, 1}, MM));
    CHECK(near(player.velocity, {0, 0, 1}, N));
}

TEST(character_3d_stands_on_a_slope_and_snaps_down_a_step)
{
    // A slab tilted 30 degrees about z (floor: under 45), and a step of 0.05 m.
    Node3D root;
    CharacterBody3D player;
    StaticBody3D ramp;
    ball(player, {0, 2, 0}, 0.5);
    box(ramp, {0, -1, 0}, {4, 1, 4});
    ramp.rotation = EulerAngles{0, 0, 2731}; // 30 degrees
    root.addChild(player);
    root.addChild(ramp);
    SceneTree tree;
    tree.setRoot(root);

    player.velocity = {0, -3, 0};
    player.moveAndSlide();
    CHECK(player.isOnFloor() && player.velocity == Vector3{});
    const Vector3 resting = player.position;
    player.velocity = {0, -0.01, 0}; // gravity alone: stays put
    player.moveAndSlide();
    CHECK(player.isOnFloor() && near(player.position, resting, MM));

    // Off the slope: with floorStopOnSlope off it slides down along the surface.
    player.floorStopOnSlope = false;
    player.velocity = {0, -0.5, 0};
    player.moveAndSlide();
    CHECK(player.position.y < resting.y && player.position.x != resting.x);

    // Snap: a flat floor 0.05 below a character walking off it.
    Node3D root2;
    CharacterBody3D walker;
    StaticBody3D top, low;
    ball(walker, {0, 0.5, 0}, 0.5);
    box(top, {-2, -1, 0}, {2, 1, 2});    // top at y = 0, ends at x = 0
    box(low, {2.5, -1.05, 0}, {2, 1, 2}); // top at y = -0.05
    root2.addChild(walker);
    root2.addChild(top);
    root2.addChild(low);
    SceneTree tree2;
    tree2.setRoot(root2);
    walker.velocity = {0, -0.01, 0};
    walker.moveAndSlide();
    CHECK(walker.isOnFloor());
    walker.velocity = {1, 0, 0}; // off the edge, horizontally
    walker.moveAndSlide();
    CHECK(walker.isOnFloor() && near(walker.position, {1, 0.45, 0}, MM));
}

// A game that eases its velocity (as the look test's wizard does) keeps what moveAndSlide leaves in it from
// frame to frame, and fixed point leaves a remainder of a raw unit. Gravity pushing into the slope must not
// become speed down it: that came back the next frame and the character crept downhill standing still.
TEST(character_3d_standing_on_a_slope_with_a_remainder_doesnt_slide)
{
    Node3D root;
    CharacterBody3D player;
    StaticBody3D ramp;
    ball(player, {0, 2, 0}, 0.5);
    box(ramp, {0, -1, 0}, {4, 1, 4});
    ramp.rotation = EulerAngles{0, 0, 2731}; // 30 degrees
    root.addChild(player);
    root.addChild(ramp);
    SceneTree tree;
    tree.setRoot(root);
    player.velocity = {0, -3, 0};
    player.moveAndSlide();
    const Vector3 resting = player.position;

    player.velocity = {fx12::fromRaw(1), 0, 0}; // the remainder
    for (int frame = 0; frame < 60; frame++)
    {
        player.velocity.y = -fx12(0.006); // gravity; x and z kept, as an easing game keeps them
        player.moveAndSlide();
    }
    CHECK(player.isOnFloor());
    CHECK(abs(player.velocity.x).raw() <= 2 && abs(player.velocity.z).raw() <= 2);
    // The remainder itself carries it 60 raw units (1.5 cm) in a second; before, it slid off the slope.
    CHECK(near(player.position, resting, 4096 / 40)); // within 2.5 cm
}

// With the down part of the velocity ending at the floor, walking up a slope still climbs it.
TEST(character_3d_walks_up_a_slope)
{
    Node3D root;
    CharacterBody3D player;
    StaticBody3D ramp;
    ball(player, {-2, 1, 0}, 0.5); // lands on the slope with the first move
    box(ramp, {0, -1, 0}, {4, 1, 4});
    ramp.rotation = EulerAngles{0, 0, 2731}; // 30 degrees: rising towards +x
    root.addChild(player);
    root.addChild(ramp);
    SceneTree tree;
    tree.setRoot(root);
    player.velocity = {0, -3, 0};
    player.moveAndSlide();
    const Vector3 start = player.position;
    for (int frame = 0; frame < 30; frame++)
    {
        player.velocity.x = fx12(0.03); // uphill, 1.8 m/s
        player.velocity.y = player.isOnFloor() ? -fx12(0.006) : player.velocity.y - fx12(0.006);
        player.moveAndSlide();
    }
    CHECK(player.isOnFloor());
    CHECK(player.position.x > start.x + fx12(0.5) && player.position.y > start.y + fx12(0.3));
}

TEST(character_3d_falls_fast_onto_a_thin_floor)
{
    // A ball of 0.5 falling 3 m a frame onto a slab 0.1 thick: moved in steps of at most 0.25, it lands
    // on top instead of passing through between frames.
    Node3D root;
    CharacterBody3D player;
    StaticBody3D slab;
    ball(player, {0, 4, 0}, 0.5);
    box(slab, {0, 0, 0}, {4, 0.05, 4});
    root.addChild(player);
    root.addChild(slab);
    SceneTree tree;
    tree.setRoot(root);
    player.velocity = {0, -3, 0};
    player.moveAndSlide();
    player.velocity = {0, -3, 0};
    player.moveAndSlide();
    CHECK(player.isOnFloor() && near(player.position, {0, 0.55, 0}, MM));
}

TEST(raycast_3d_and_ray_cast_node)
{
    Node3D root;
    StaticBody3D floor;
    Area3D zone;
    RayCast3D ray;
    box(floor, {0, -0.5, 0}, {8, 0.5, 8}); // top at y = 0
    ball(zone, {0, 2, 0}, 0.5);
    ray.position = {0, 5, 0};
    ray.targetPosition = {0, -10, 0};
    root.addChild(floor);
    root.addChild(zone);
    root.addChild(ray);
    SceneTree tree;
    tree.setRoot(root);

    CHECK(ray.isColliding() && ray.collider() == &floor); // areas aren't hit unless asked
    CHECK(near(ray.collisionPoint(), {0, 0, 0}, MM));
    CHECK(near(ray.collisionNormal(), Vector3::UP, N));

    ray.collideWithAreas = true;
    ray.forceRaycastUpdate();
    CHECK(ray.collider() == &zone);
    CHECK(near(ray.collisionPoint(), {0, 2.5, 0}, MM));

    RayQuery3D q;
    q.from = {0, 0, 0}; // starting inside nothing: on the floor's top, heading up
    q.to = {0, 10, 0};
    CHECK(!tree.physics3d().raycast(q));
    q.mask = 2; // the floor is on layer 1 only
    q.from = {0, 5, 0};
    q.to = {0, -5, 0};
    CHECK(!tree.physics3d().raycast(q));
}

namespace {
std::string events3d;
void onBodyIn3d(PhysicsBody3D &) { events3d += "in "; }
void onBodyOut3d(PhysicsBody3D &) { events3d += "out "; }
} // namespace

TEST(area_3d_reports_bodies)
{
    events3d.clear();
    Node3D root;
    Area3D zone;
    PhysicsBody3D b;
    box(zone, {0, 0, 0}, {1, 1, 1});
    zone.mask = 1;
    ball(b, {4, 0, 0}, 0.5);
    root.addChild(zone);
    root.addChild(b);
    SceneTree tree;
    tree.setRoot(root);
    zone.bodyEntered.connect<&onBodyIn3d>();
    zone.bodyExited.connect<&onBodyOut3d>();

    tree.propagate();
    tree.physics3d().update();
    CHECK(events3d.empty());
    b.moveAndCollide({-3, 0, 0}); // 1 m from the zone's centre: the ball reaches into it
    tree.propagate();
    tree.physics3d().update();
    CHECK(events3d == "in ");
    b.moveAndCollide({3, 0, 0});
    tree.propagate();
    tree.physics3d().update();
    CHECK(events3d == "in out ");
}

TEST(area_3d_sees_a_shape_change_without_a_move)
{
    // The overlap pass keeps each world shape while nothing it is made from changes: a radius, a
    // shape kind or a position changed (even without propagate) must still count.
    Node3D root;
    Area3D zone;
    PhysicsBody3D b;
    box(zone, {0, 0, 0}, {1, 1, 1});
    zone.mask = 1;
    ball(b, {3, 0, 0}, 0.5);
    root.addChild(zone);
    root.addChild(b);
    SceneTree tree;
    tree.setRoot(root);
    PhysicsServer3D &server = tree.physics3d();
    tree.propagate();
    server.update();
    CHECK(!server.isOverlapping(zone));
    b.radius = 2.5; // reaches 0.5 into the zone
    server.update();
    CHECK(server.isOverlapping(zone));
    b.radius = 0.5;
    server.update();
    CHECK(!server.isOverlapping(zone));
    b.shape = CollisionShape3D::Box;
    b.halfSize = {2.5, 0.5, 0.5};
    server.update();
    CHECK(server.isOverlapping(zone));
    b.position.x = 6; // moved by a script, not yet propagated
    server.update();
    CHECK(!server.isOverlapping(zone));
    tree.propagate();
    server.update();
    CHECK(!server.isOverlapping(zone));
    zone.halfSize = {4, 1, 1}; // the detector itself grows
    server.update();
    CHECK(server.isOverlapping(zone));
}

TEST(collision_objects_3d_overlap_tests)
{
    Node3D root;
    Area3D a, b, c, d;
    box(a, {0, 0, 0}, {0.5, 0.5, 0.5});
    box(b, {0.9, 0, 0}, {0.5, 0.5, 0.5});   // boxes overlapping by 0.1
    ball(c, {0, 0.9, 0}, 0.5);              // a ball 0.1 into a's top
    ball(d, {0, 0, 1.0}, 0.5);              // touching a's face only
    root.addChild(a);
    root.addChild(b);
    root.addChild(c);
    root.addChild(d);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(a.overlaps(b));
    CHECK(a.overlaps(c));
    CHECK(!a.overlaps(d));
    CHECK(!c.overlaps(d));
}

TEST(bodies_and_areas_in_a_sphere)
{
    Node3D root;
    StaticBody3D nearBall, crate, floor;
    Area3D zone;
    ball(nearBall, {2, 0, 0}, 0.5);
    box(crate, {0, 0, 3}, {0.5, 0.5, 0.5});
    floor.shape = CollisionShape3D::WorldBoundary;
    floor.position = {0, -5, 0};
    ball(zone, {0, 1, 0}, 0.5);
    zone.layer = 2;
    root.addChild(nearBall);
    root.addChild(crate);
    root.addChild(floor);
    root.addChild(zone);
    SceneTree tree;
    tree.setRoot(root);
    tree.propagate();
    tree.physics3d().update();

    const PhysicsServer3D &p = tree.physics3d();
    PhysicsBody3D *bodies[4] = {};
    Area3D *areas[4] = {};
    CHECK(p.bodiesInSphere({0, 0, 0}, 1.4, 1, bodies, 4) == 0);
    CHECK(p.bodiesInSphere({0, 0, 0}, 1.6, 1, bodies, 4) == 1 && bodies[0] == &nearBall);
    CHECK(p.bodiesInSphere({0, 0, 0}, 2.6, 1, bodies, 4) == 2 && bodies[1] == &crate);
    CHECK(p.bodiesInSphere({0, 0, 0}, 2.6, 1, bodies, 1) == 2); // counted past the capacity
    CHECK(p.bodiesInSphere({9, -4, 9}, 1.1, 1, bodies, 4) == 1 && bodies[0] == &floor);
    CHECK(p.bodiesInSphere({2, 0, 0}, 0, 1, bodies, 4) == 0);
    CHECK(p.areasInSphere({0, 0, 0}, 1, 1, areas, 4) == 0);
    CHECK(p.areasInSphere({0, 0, 0}, 1, 2, areas, 4) == 1 && areas[0] == &zone);
}

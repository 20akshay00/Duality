// Tests for physics bodies and queries: moveAndCollide, moveAndSlide (floors and
// walls), bounce, raycasts and RayCast2D, Area2D's body signals, layers.

#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/physics_body2d.h"
#include "duality/nodes/2d/physics/ray_cast2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <string>

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector2 a, Vector2 b, int tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }
constexpr int PX = 4096 / 20; // positions: within 1/20 px

void box(CollisionObject2D &o, Vector2 at, Vector2 half)
{
    o.shape = CollisionShape::Rect;
    o.position = at;
    o.halfSize = half;
}

void ball(CollisionObject2D &o, Vector2 at, fx12 radius)
{
    o.shape = CollisionShape::Circle;
    o.position = at;
    o.radius = radius;
}

} // namespace

TEST(move_and_collide_stops_at_a_wall)
{
    Node2D root;
    CharacterBody2D b;
    StaticBody2D wall;
    ball(b, {0, 0}, 4);
    box(wall, {50, 0}, {10, 50}); // its left face at x = 40
    root.addChild(b);
    root.addChild(wall);
    SceneTree tree;
    tree.setRoot(root);

    KinematicCollision2D c = b.moveAndCollide({100, 0});
    CHECK(c && c.collider == &wall);
    CHECK(c.normal == (Vector2{-1, 0}));
    CHECK(near(b.position, {36, 0}, PX)); // the ball's edge at 40
    CHECK(near(c.travel + c.remainder, {100, 0}, 1));
    CHECK(near(c.position, {40, 0}, PX));

    // Bouncing: the velocity's part into the wall reverses.
    CHECK((Vector2{3, 2}.bounce(c.normal)) == (Vector2{-3, 2}));
    CHECK((Vector2{3, 2}.slide(c.normal)) == (Vector2{0, 2}));

    // Touching it now: moving away or along is free.
    CHECK(!b.moveAndCollide({-5, 0}, true));
    CHECK(!b.moveAndCollide({0, 5}, true));
    CHECK(b.moveAndCollide({5, 0}, true)); // further in: blocked at once
}

TEST(test_only_moves_nothing_and_layers_filter)
{
    Node2D root;
    CharacterBody2D b;
    StaticBody2D wall;
    ball(b, {0, 0}, 4);
    box(wall, {50, 0}, {10, 50});
    wall.layer = 2; // not in the body's mask (1)
    root.addChild(b);
    root.addChild(wall);
    SceneTree tree;
    tree.setRoot(root);

    CHECK(!b.moveAndCollide({100, 0}, true));
    CHECK(b.position == (Vector2{0, 0}));
    b.mask = 2;
    CHECK(b.moveAndCollide({100, 0}, true));
    CHECK(b.position == (Vector2{0, 0}));
}

TEST(areas_dont_block_bodies)
{
    Node2D root;
    CharacterBody2D b;
    Area2D zone;
    ball(b, {0, 0}, 4);
    box(zone, {50, 0}, {10, 50});
    root.addChild(b);
    root.addChild(zone);
    SceneTree tree;
    tree.setRoot(root);
    CHECK(!b.moveAndCollide({100, 0}));
    CHECK(b.position == (Vector2{100, 0}));
}

TEST(move_and_slide_lands_and_runs_along_a_floor)
{
    Node2D root;
    CharacterBody2D b;
    StaticBody2D floor;
    box(b, {0, 0}, {4, 4});
    box(floor, {0, 20}, {100, 10}); // its top at y = 10: the body rests at y = 6
    root.addChild(b);
    root.addChild(floor);
    SceneTree tree;
    tree.setRoot(root);

    b.velocity = {2, 8}; // falling and running
    CHECK(b.moveAndSlide());
    CHECK(b.isOnFloor() && !b.isOnWall() && !b.isOnCeiling());
    CHECK(b.floorNormal() == (Vector2{0, -1}));
    CHECK(near(b.position, {2, 6}, PX)); // the fall stops; the run carries on
    CHECK(b.velocity == (Vector2{2, 0}));
    CHECK(b.slideCollisionCount() == 1 && b.slideCollision(0).collider == &floor);

    b.velocity.y += 1; // gravity, next frame: still on the floor, still running
    b.moveAndSlide();
    CHECK(b.isOnFloor());
    CHECK(near(b.position, {4, 6}, PX));

    b.velocity = {0, -3}; // a jump: leaves the floor
    CHECK(!b.moveAndSlide());
    CHECK(!b.isOnFloor());
}

TEST(move_and_slide_meets_walls_and_ceilings)
{
    Node2D root;
    CharacterBody2D b;
    StaticBody2D wall, ceiling;
    box(b, {0, 0}, {4, 4});
    box(wall, {20, 0}, {10, 100});      // left face at x = 10
    box(ceiling, {0, -20}, {100, 10});  // bottom face at y = -10
    root.addChild(b);
    root.addChild(wall);
    root.addChild(ceiling);
    SceneTree tree;
    tree.setRoot(root);

    b.velocity = {10, 0};
    b.moveAndSlide();
    CHECK(b.isOnWall() && !b.isOnFloor());
    CHECK(near(b.position, {6, 0}, PX));
    b.velocity = {0, -10};
    b.moveAndSlide();
    CHECK(b.isOnCeiling());
    CHECK(near(b.position, {6, -6}, PX));
}

TEST(a_ball_bounces_inside_a_box)
{
    // Four walls around (0, 0); a ball moving diagonally bounces for many frames
    // and never leaves (no tunnelling, no sticking).
    Node2D root;
    CharacterBody2D b;
    StaticBody2D walls[4];
    ball(b, {0, 0}, 3);
    box(walls[0], {-50, 0}, {5, 60});
    box(walls[1], {50, 0}, {5, 60});
    box(walls[2], {0, -50}, {60, 5});
    box(walls[3], {0, 50}, {60, 5});
    root.addChild(b);
    for (StaticBody2D &w : walls)
        root.addChild(w);
    SceneTree tree;
    tree.setRoot(root);

    Vector2 v{fx12::fromRaw(5 * 4096 + 1234), fx12::fromRaw(3 * 4096 + 777)};
    int bounces = 0;
    for (int frame = 0; frame < 600; frame++)
    {
        Vector2 motion = v;
        for (int i = 0; i < 2; i++) // the rest of the motion after a bounce
            if (KinematicCollision2D c = b.moveAndCollide(motion))
            {
                v = v.bounce(c.normal);
                motion = c.remainder.bounce(c.normal);
                bounces++;
            }
            else
                break;
        CHECK(b.position.x > -42 && b.position.x < 42 && b.position.y > -42 && b.position.y < 42);
    }
    CHECK(bounces > 40);
}

TEST(raycast_finds_the_nearest_and_respects_kinds)
{
    Node2D root;
    StaticBody2D near1, far1;
    Area2D zone;
    box(near1, {50, 0}, {10, 10});
    box(far1, {100, 0}, {10, 10});
    box(zone, {20, 0}, {5, 5});
    zone.layer = 1;
    root.addChild(far1);
    root.addChild(near1);
    root.addChild(zone);
    SceneTree tree;
    tree.setRoot(root);
    PhysicsServer &server = tree.physics();

    PhysicsHit hit = server.raycast({{0, 0}, {200, 0}});
    CHECK(hit && hit.collider == &near1);
    CHECK(near(hit.point, {40, 0}, PX) && hit.normal == (Vector2{-1, 0}));

    RayQuery withAreas{{0, 0}, {200, 0}};
    withAreas.areas = true;
    CHECK(server.raycast(withAreas).collider == &zone);

    RayQuery excluded{{0, 0}, {200, 0}};
    excluded.exclude = &near1;
    CHECK(server.raycast(excluded).collider == &far1);

    CHECK(!server.raycast({{0, 30}, {200, 30}})); // passes beside them all
    CHECK(!server.raycast({{45, 0}, {30, 0}}));   // starts inside near1, heads out
}

TEST(raycast2d_follows_its_node)
{
    Node2D root;
    StaticBody2D wall;
    RayCast2D ray;
    box(wall, {0, 80}, {50, 10}); // top face at y = 70
    ray.position = {10, 0};       // pointing down 100 px (targetPosition, rotated with it)
    ray.targetPosition = {0, 100};
    root.addChild(wall);
    root.addChild(ray);
    SceneTree tree;
    tree.setRoot(root);

    CHECK(ray.isColliding() && ray.collider() == &wall);
    CHECK(near(ray.collisionPoint(), {10, 70}, PX));
    CHECK(ray.collisionNormal() == (Vector2{0, -1}));

    ray.rotation = -8192; // a quarter turn anticlockwise: now pointing right, at nothing
    CHECK(ray.isColliding());  // kept for this frame...
    ray.forceRaycastUpdate();  // ...until asked again
    CHECK(!ray.isColliding());
    ray.rotation = 0;
    tree.physics().update(); // the next frame
    CHECK(ray.isColliding());
}

namespace {
std::string bodyEvents;
void onBodyIn(PhysicsBody2D &) { bodyEvents += "in "; }
void onBodyOut(PhysicsBody2D &) { bodyEvents += "out "; }
} // namespace

TEST(areas_report_bodies)
{
    std::string &events = bodyEvents;
    events.clear();
    Node2D root;
    Area2D zone;
    CharacterBody2D b;
    box(zone, {0, 0}, {10, 10});
    zone.mask = 1;
    ball(b, {40, 0}, 4);
    root.addChild(zone);
    root.addChild(b);
    SceneTree tree;
    tree.setRoot(root);
    zone.bodyEntered.connect<&onBodyIn>();
    zone.bodyExited.connect<&onBodyOut>();

    tree.propagate();
    tree.physics().update();
    CHECK(events.empty());
    b.moveAndCollide({-40, 0});
    tree.propagate();
    tree.physics().update();
    CHECK(events == "in ");
    b.moveAndCollide({40, 0});
    tree.propagate();
    tree.physics().update();
    CHECK(events == "in out ");
}

// Tests for moving platforms in 3D (site/internals/physics.md): StaticBody3Ds that carry the characters
// standing on them, push those in their way, and crush them; what a jump keeps of the speed.

#include "duality/nodes/3d/paths/path3d.h"
#include "duality/nodes/3d/paths/path_follow3d.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, fx12 tolerance = 0.005) { return abs(a - b) <= tolerance; }
bool near(Vector3 a, Vector3 b, fx12 tolerance = 0.005)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}

void box(CollisionObject3D &o, Vector3 at, Vector3 half)
{
    o.shape = CollisionShape3D::Box;
    o.position = at;
    o.halfSize = half;
}

// A lift 4 x 1 x 4 with its top at y = 0, and a capsule 1 m tall, 0.25 round, standing on it.
struct Lift
{
    Node3D root;
    StaticBody3D lift, other;
    CharacterBody3D rider;
    SceneTree tree;

    explicit Lift(Vector3 riderAt = {0, 0.5, 0})
    {
        box(lift, {0, -0.5, 0}, {2, 0.5, 2});
        box(other, {50, 50, 50}, {0.5, 0.5, 0.5});
        rider.radius = 0.25;
        rider.height = 1;
        rider.position = riderAt;
        root.addChild(lift);
        root.addChild(other);
        root.addChild(rider);
        tree.setRoot(root);
        frame();
    }

    // One frame: the rider's script (gravity), then what moves the lift, as in app::loop().
    void frame(Vector3 liftMotion = {})
    {
        rider.velocity = {0, rider.velocity.y - fx12(0.003), 0};
        rider.moveAndSlide();
        lift.position += liftMotion;
        endFrame();
    }
    void endFrame()
    {
        tree.propagate();
        tree.physics3d().update();
    }
    fx12 feet() const { return rider.globalPosition().y - fx12(0.5); }
    fx12 top() const { return lift.globalPosition().y + fx12(0.5); }
};

} // namespace

TEST(platform_3d_carries_its_rider_in_the_same_frame)
{
    for (const Vector3 motion : {Vector3{0.05, 0, 0}, Vector3{0, 0.1, 0}, Vector3{0, -0.1, 0}, Vector3{-0.02, 0.03, 0.04},
                                 Vector3{0.2, -0.2, 0.1}})
    {
        Lift l;
        const Vector3 offset = l.rider.globalPosition() - l.lift.globalPosition();
        bool together = true;
        for (int i = 0; i < 600; i++)
        {
            l.frame(i / 20 % 2 ? -motion : motion); // there and back, so that it stays in range
            together = together && near(l.rider.globalPosition() - l.lift.globalPosition(), offset) && l.rider.isOnFloor();
        }
        CHECK(together);
        CHECK(!l.rider.crushed());
    }
}

TEST(platform_3d_on_a_path_carries_too)
{
    Node3D root;
    Path3D path;
    PathFollow3D follow;
    StaticBody3D lift;
    CharacterBody3D rider;
    const Vector3 points[] = {{0, 0, 0}, {3, 2, 0}, {6, 0, 3}};
    path.setPoints(Point3List{points, 3});
    box(lift, {0, -0.5, 0}, {2, 0.5, 2});
    rider.radius = 0.25;
    rider.height = 1;
    rider.position = {0, 0.5, 0};
    follow.loop = false;
    follow.rotates = false;
    root.addChild(path);
    path.addChild(follow);
    follow.addChild(lift);
    root.addChild(rider);
    SceneTree tree;
    tree.setRoot(root);
    bool together = true;
    for (int i = 0; i < 300; i++)
    {
        rider.velocity.y -= 0.003;
        rider.moveAndSlide();
        follow.progress += 0.04;
        tree.propagate();
        tree.physics3d().update();
        together = together && near(rider.globalPosition(), lift.globalPosition() + Vector3{0, 1, 0});
    }
    CHECK(together);
    CHECK(near(rider.globalPosition().x, 6, 0.05));
}

TEST(turntable_and_rocking_platform_carry_without_drift)
{
    {
        // Four full turns in 640 frames, 1.5 m from the middle.
        Lift l({1.5, 0.5, 0});
        bool onCircle = true;
        for (int i = 0; i < 640; i++)
        {
            l.lift.rotation.y += 32768 * 4 / 640; // rounded down: short of four turns by a little
            l.frame();
            const Vector3 p = l.rider.globalPosition();
            onCircle = onCircle && near(Vector3{p.x, 0, p.z}.length(), 1.5, 0.02) && near(l.feet(), 0) && l.rider.isOnFloor();
        }
        CHECK(onCircle);
        const Vector3 expected = Basis::fromEuler(l.lift.rotation) * Vector3{1.5, 0, 0};
        CHECK(near(l.rider.globalPosition(), expected + Vector3{0, 0.5, 0}, 0.03));
        CHECK(l.rider.rotation == EulerAngles{}); // it keeps facing the way it did
    }
    // Rocking 11 degrees each way for 600 frames: it stays where it stood along the platform.
    Lift l({1, 0.5, 0.5});
    bool stood = true;
    for (int i = 0; i < 600; i++)
    {
        const int phase = i % 40;
        l.lift.rotation.z += phase < 10 || phase >= 30 ? 100 : -100;
        l.frame();
        stood = stood && l.rider.isOnFloor() && !l.rider.crushed();
    }
    CHECK(stood);
    CHECK(near(l.rider.globalPosition(), {1, 0.5, 0.5}, 0.05));
}

TEST(rider_3d_stops_at_walls_and_is_crushed_at_a_ceiling)
{
    {
        Lift l; // the wall's face at x = 0.5: the rider's side stops there, the lift goes on
        box(l.other, {1, 1.2, 0}, {0.5, 1, 2});
        l.endFrame();
        for (int i = 0; i < 20; i++)
            l.frame({0.05, 0, 0});
        CHECK(near(l.rider.globalPosition(), {0.25, 0.5, 0}, 0.01));
        CHECK(l.rider.isOnFloor() && !l.rider.crushed());
    }
    Lift l; // a ceiling 10 cm over the rider's head
    box(l.other, {0, 1.6, 0}, {2, 0.5, 2});
    l.endFrame();
    for (int i = 0; i < 10; i++)
        l.frame({0, 0.01, 0});
    CHECK(!l.rider.crushed());
    int crushedAt = -1;
    for (int i = 0; i < 10 && crushedAt < 0; i++)
    {
        l.frame({0, 0.01, 0});
        if (l.rider.crushed())
            crushedAt = i;
    }
    CHECK(crushedAt >= 1 && crushedAt <= 4);
    l.frame({0, -0.2, 0});
    CHECK(!l.rider.crushed());
}

TEST(platform_3d_pushes_who_is_in_its_way)
{
    // Standing on the lift, which stays still, while a door closes from the left: slowly, and faster than the
    // rider is wide.
    for (const fx12 speed : {fx12(0.05), fx12(0.75)})
    {
        Lift l;
        box(l.other, {-2, 1.05, 0}, {0.5, 1, 1});
        l.endFrame();
        for (fx12 moved = 0; moved < fx12(1.5); moved += speed)
        {
            l.other.position.x += speed;
            l.frame();
        }
        CHECK(near(l.rider.globalPosition().x, l.other.position.x + fx12(0.75), 0.01));
        CHECK(near(l.feet(), 0));
        CHECK(!l.rider.crushed());
    }

    Lift press; // from above, its lower side 10 cm over the head
    box(press.other, {0, 1.6, 0}, {1, 0.5, 1});
    press.endFrame();
    int crushedAt = -1;
    for (int i = 0; i < 60 && crushedAt < 0; i++)
    {
        press.other.position.y -= 0.005;
        press.frame();
        if (press.rider.crushed())
            crushedAt = i;
    }
    CHECK(crushedAt >= 20 && crushedAt <= 28);

    Lift layers; // not on the rider's mask: neither carried nor pushed
    box(layers.other, {-2, 1.05, 0}, {0.5, 1, 1});
    layers.other.layer = 2;
    layers.endFrame();
    for (int i = 0; i < 30; i++)
    {
        layers.other.position.x += 0.05;
        layers.frame();
    }
    CHECK(near(layers.rider.globalPosition(), {0, 0.5, 0}));
}

TEST(leaving_a_platform_3d_keeps_its_speed)
{
    struct Case
    {
        PlatformOnLeave onLeave;
        Vector3 motion, velocity;
    };
    for (const Case &c : {Case{PlatformOnLeave::Add, {0.05, -0.02, 0.03}, {0.05, 0.08, 0.03}},
                          Case{PlatformOnLeave::AddUpward, {0.05, -0.02, 0.03}, {0.05, 0.1, 0.03}},
                          Case{PlatformOnLeave::AddUpward, {0.05, 0.02, 0.03}, {0.05, 0.12, 0.03}},
                          Case{PlatformOnLeave::DoNothing, {0.05, -0.02, 0.03}, {0, 0.1, 0}}})
    {
        Lift l;
        l.rider.platformOnLeave = c.onLeave;
        for (int i = 0; i < 5; i++)
            l.frame(c.motion);
        CHECK(near(l.rider.platformVelocity(), c.motion, 0.001));
        const Vector3 from = l.rider.position;
        l.rider.velocity = {0, 0.1, 0};
        l.rider.moveAndSlide();
        l.lift.position += c.motion;
        l.endFrame();
        CHECK(!l.rider.isOnFloor());
        CHECK(near(l.rider.velocity, c.velocity, 0.001));
        CHECK(near(l.rider.position - from, c.velocity, 0.002)); // this frame already
        CHECK(near(l.rider.platformVelocity(), c.motion, 0.001)); // kept in the air
    }
}

TEST(what_isnt_carried_3d)
{
    {
        Lift l; // a jump to a new place carries nobody
        l.frame({1.5, 0, 0});
        CHECK(near(l.rider.globalPosition().x, 0));
    }
    {
        Lift l; // freed under the rider
        l.frame({0.1, 0, 0});
        l.lift.removeFromParent();
        l.frame();
        l.frame();
        CHECK(!l.rider.isOnFloor());
    }
    {
        Lift l; // no moveAndSlide() this frame: climbing, or driven by an animation
        l.lift.position.x += 0.1;
        l.endFrame();
        CHECK(near(l.rider.globalPosition().x, 0));
    }
    {
        Lift l; // the game puts the rider elsewhere after its move
        l.frame();
        l.rider.position = {10, 5, 0};
        l.lift.position.x += 0.1;
        l.endFrame();
        CHECK(l.rider.globalPosition() == (Vector3{10, 5, 0}));
    }
    {
        // A lift and a rider under one moving, turned node: they move once.
        Node3D root, ship;
        StaticBody3D deck;
        CharacterBody3D rider;
        box(deck, {0, -0.5, 0}, {2, 0.5, 2});
        rider.radius = 0.25;
        rider.height = 1;
        rider.position = {1, 0.5, 0};
        ship.rotation = EulerAngles{0, 3000, 0};
        root.addChild(ship);
        ship.addChild(deck);
        ship.addChild(rider);
        SceneTree tree;
        tree.setRoot(root);
        for (int i = 0; i < 50; i++)
        {
            rider.velocity.y -= 0.003;
            rider.moveAndSlide();
            ship.position += Vector3{0.05, i % 2 ? fx12(0.02) : fx12(-0.02), 0};
            tree.propagate();
            tree.physics3d().update();
        }
        CHECK(near(rider.position, {1, 0.5, 0}, 0.02));
        CHECK(rider.isOnFloor() && near(rider.platformVelocity(), {0.05, 0.02, 0}));
    }
    {
        // Under a turned parent that stays still, the rider is carried by a lift outside it.
        Lift l;
        Node3D turned;
        turned.rotation = EulerAngles{0, 3000, 0};
        l.root.addChild(turned);
        l.rider.removeFromParent();
        turned.addChild(l.rider);
        l.endFrame();
        for (int i = 0; i < 20; i++)
            l.frame({0.05, 0, 0});
        CHECK(near(l.rider.globalPosition(), {1, 0.5, 0}, 0.03));
    }
}

TEST(a_static_body_3d_that_moves_itself_carries_once)
{
    // A ball rolled by moveAndCollide() under a character: seen at its new place after the next pass only.
    Lift l({0, 2, 0});
    l.lift.shape = CollisionShape3D::Sphere;
    l.lift.radius = 1;
    l.lift.mask = 0;
    l.lift.position = {0, 0.5, 0};
    l.endFrame();
    for (int i = 0; i < 20; i++)
    {
        l.rider.velocity = {0, -0.003, 0};
        l.rider.moveAndSlide();
        l.lift.moveAndCollide({0.02, 0, 0});
        l.endFrame();
    }
    CHECK(near(l.rider.globalPosition().x, l.lift.globalPosition().x, 0.02));
}

TEST(a_3d_riders_children_move_with_it_before_the_overlap_pass)
{
    Lift l;
    Area3D hitbox, coin;
    hitbox.radius = 0.25;
    hitbox.mask = 2;
    coin.radius = 0.25;
    coin.layer = 2;
    coin.position = {0.6, 0.5, 0}; // 10 cm beyond the hitbox
    l.rider.addChild(hitbox);
    l.root.addChild(coin);
    l.endFrame();
    CHECK(!l.tree.physics3d().isOverlapping(coin));
    l.frame({0.2, 0, 0});
    CHECK(l.tree.physics3d().isOverlapping(coin));
    CHECK(hitbox.globalPosition() == l.rider.globalPosition());
}

TEST(basis_carried_to_turns_without_drift)
{
    Vector3 p{3, 1, -2};
    Basis from;
    for (int i = 1; i <= 32768 / 64; i++) // a full turn about y in small steps, with a lean
    {
        const Basis to = Basis::fromEuler({i * 128, i * 64, 0});
        p = from.carriedTo(to, p);
        from = to;
    }
    CHECK(near(p, {3, 1, -2}, 0.01));
    const Basis grown = Basis::fromScale({2, 2, 2});
    CHECK(Basis{}.carriedTo(grown, {1, 2, 3}) == (Vector3{2, 4, 6}));
    CHECK(grown.carriedTo(Basis{}, {2, 4, 6}) == (Vector3{1, 2, 3}));
    CHECK((Basis{{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}}.carriedTo(Basis{}, {1, 2, 3})) == (Vector3{-1, 2, 3}));
}

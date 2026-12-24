// Tests for moving platforms (site/internals/physics.md): StaticBody2Ds that carry the characters
// standing on them, push those in their way, and crush them; what a jump keeps of the speed.

#include "duality/nodes/2d/paths/path2d.h"
#include "duality/nodes/2d/paths/path_follow2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, fx12 tolerance = 0.05) { return abs(a - b) <= tolerance; }

void box(CollisionObject2D &o, Vector2 at, Vector2 half)
{
    o.shape = CollisionShape::Rect;
    o.position = at;
    o.halfSize = half;
}

// A lift 40x8 with its top at y = 100, and a rider 8x16 standing on it.
struct Lift
{
    Node2D root;
    StaticBody2D lift, other;
    CharacterBody2D rider;
    SceneTree tree;

    Lift()
    {
        box(lift, {100, 104}, {20, 4});
        box(rider, {100, 92}, {4, 8});
        box(other, {1000, 1000}, {4, 4});
        root.addChild(lift);
        root.addChild(other);
        root.addChild(rider);
        tree.setRoot(root);
        frame();
    }

    // One frame: the rider's script (gravity, `walk` sideways), then what moves the lift, as in app::loop().
    void frame(Vector2 liftMotion = {}, fx12 walk = 0)
    {
        rider.velocity.x = walk;
        rider.velocity.y += 0.25;
        rider.moveAndSlide();
        lift.position += liftMotion;
        endFrame();
    }
    void endFrame()
    {
        tree.propagate();
        tree.physics().update();
    }
    fx12 feet() const { return rider.globalPosition().y + 8; }
    fx12 top() const { return lift.globalPosition().y - 4; }
};

} // namespace

TEST(platform_carries_its_rider_in_the_same_frame)
{
    for (const Vector2 motion : {Vector2{1.5, 0}, Vector2{0, 2}, Vector2{0, -2}, Vector2{-0.7, 0.3}, Vector2{3, -4}})
    {
        Lift l;
        const Vector2 offset = l.rider.globalPosition() - l.lift.globalPosition();
        bool together = true;
        for (int i = 0; i < 600; i++)
        {
            // There and back, so that it stays in range.
            l.frame(i / 20 % 2 ? -motion : motion);
            const Vector2 now = l.rider.globalPosition() - l.lift.globalPosition();
            together = together && near(now.x, offset.x) && near(now.y, offset.y) && l.rider.isOnFloor();
        }
        CHECK(together);
        CHECK(!l.rider.crushed());
    }
}

TEST(platform_moved_by_a_tween_or_a_path_carries_too)
{
    {
        Lift l;
        l.lift.createTween().tweenProperty(l.lift, "position", Vector2{180, 60}, 300);
        for (int i = 0; i < 600; i++)
        {
            l.rider.velocity.y += 0.25;
            l.rider.moveAndSlide();
            tweens::update();
            l.endFrame();
            CHECK(near(l.feet(), l.top()));
        }
        CHECK(near(l.rider.globalPosition().x, 180, 0.2));
    }
    Node2D root;
    Path2D path;
    PathFollow2D follow;
    StaticBody2D lift;
    CharacterBody2D rider;
    const Vector2 points[] = {{50, 100}, {150, 60}, {250, 100}};
    path.setPoints(PointList{points, 3});
    box(lift, {0, 0}, {20, 4});
    box(rider, {50, 88}, {4, 8});
    follow.loop = false;
    follow.rotates = false;
    root.addChild(path);
    path.addChild(follow);
    follow.addChild(lift);
    root.addChild(rider);
    SceneTree tree;
    tree.setRoot(root);
    for (int i = 0; i < 300; i++)
    {
        rider.velocity.y += 0.25;
        rider.moveAndSlide();
        follow.progress += 1;
        tree.propagate();
        tree.physics().update();
        CHECK(near(rider.globalPosition().y + 8, lift.globalPosition().y - 4));
    }
    CHECK(near(rider.globalPosition().x, 250, 0.3));
}

TEST(turning_platform_carries_without_drift)
{
    // A bar rocking 11 degrees each way for 600 frames. The rider stays where it stood along the bar.
    Lift l;
    box(l.lift, {100, 104}, {40, 4});
    l.rider.position = {120, 92};
    l.endFrame();
    l.frame();
    l.frame();
    bool stood = true;
    for (int i = 0; i < 600; i++)
    {
        const int phase = i % 40;
        l.lift.rotation += phase < 10 || phase >= 30 ? 100 : -100;
        l.frame();
        stood = stood && l.rider.isOnFloor();
    }
    CHECK(stood);
    CHECK(near(l.rider.globalPosition().x, 120, 1));
    CHECK(near(l.feet(), 100, 1));
    CHECK(!l.rider.crushed());
}

TEST(rider_stops_at_walls_and_is_crushed_at_a_ceiling)
{
    {
        Lift l; // the wall's face at x = 110: the rider's side stops there, the lift goes on
        box(l.other, {120, 90}, {10, 9});
        l.endFrame();
        for (int i = 0; i < 12; i++)
            l.frame({1, 0});
        CHECK(near(l.rider.globalPosition().x, 106));
        CHECK(near(l.feet(), 100));
        CHECK(l.rider.isOnFloor() && !l.rider.crushed());
    }
    Lift l; // a ceiling at y = 80, 4 px over the rider's head
    box(l.other, {100, 70}, {30, 10});
    l.endFrame();
    for (int i = 0; i < 4; i++)
        l.frame({0, -1});
    CHECK(!l.rider.crushed());
    CHECK(near(l.rider.globalPosition().y, 88));
    l.frame({0, -1});
    CHECK(l.rider.crushed());
    l.frame({0, 4});
    CHECK(!l.rider.crushed());
}

TEST(platform_pushes_who_is_in_its_way)
{
    Lift l; // standing on the lift, which stays still; a door closes from the left
    box(l.other, {80, 88}, {8, 8});
    l.endFrame();
    for (int i = 0; i < 12; i++)
    {
        l.other.position.x += 2;
        l.frame();
    }
    CHECK(near(l.rider.globalPosition().x, 80 + 24 + 8 + 4)); // against the door's right side
    CHECK(!l.rider.crushed());

    Lift press; // from above, slowly: crushed against the lift once it is a quarter pixel in
    box(press.other, {100, 76}, {20, 4}); // its lower side at 80, the head at 84
    press.endFrame();
    int crushedAt = -1;
    for (int i = 0; i < 60 && crushedAt < 0; i++)
    {
        press.other.position.y += 0.125;
        press.frame();
        if (press.rider.crushed())
            crushedAt = i;
    }
    CHECK(crushedAt >= 32 && crushedAt <= 36);

    Lift layers; // not on the rider's mask: neither carried nor pushed
    box(layers.other, {80, 88}, {8, 8});
    layers.other.layer = 2;
    layers.endFrame();
    for (int i = 0; i < 12; i++)
    {
        layers.other.position.x += 2;
        layers.frame();
    }
    CHECK(near(layers.rider.globalPosition().x, 100));
}

TEST(one_way_platform_carries_and_lets_pass)
{
    Lift l;
    l.lift.oneWay = true;
    for (int i = 0; i < 30; i++)
        l.frame({0, -1});
    CHECK(near(l.feet(), l.top()));
    CHECK(l.rider.isOnFloor());

    // Coming down onto a rider's head, it passes.
    Lift under;
    box(under.other, {100, 70}, {20, 2});
    under.other.oneWay = true;
    under.endFrame();
    for (int i = 0; i < 15; i++)
    {
        under.other.position.y += 1;
        under.frame();
        CHECK(!under.rider.crushed());
    }
    CHECK(near(under.feet(), 100));

    // Rising past a character in the air, it catches it.
    Lift caught;
    caught.lift.oneWay = true;
    caught.rider.position = {100, 82};
    caught.rider.velocity = {};
    caught.endFrame();
    for (int i = 0; i < 20; i++)
        caught.frame({0, -4});
    CHECK(near(caught.feet(), caught.top()));
}

TEST(leaving_a_platform_keeps_its_speed)
{
    struct Case
    {
        PlatformOnLeave onLeave;
        Vector2 motion, velocity;
    };
    for (const Case &c : {Case{PlatformOnLeave::Add, {2, 1}, {2, -3}}, Case{PlatformOnLeave::AddUpward, {2, 1}, {2, -4}},
                          Case{PlatformOnLeave::AddUpward, {2, -1}, {2, -5}}, Case{PlatformOnLeave::DoNothing, {2, 1}, {0, -4}}})
    {
        Lift l;
        l.rider.platformOnLeave = c.onLeave;
        for (int i = 0; i < 5; i++)
            l.frame(c.motion);
        CHECK(l.rider.platformVelocity() == c.motion);
        const Vector2 from = l.rider.position;
        l.rider.velocity = {0, -4};
        l.rider.moveAndSlide();
        l.lift.position += c.motion;
        l.endFrame();
        CHECK(!l.rider.isOnFloor());
        CHECK(l.rider.velocity == c.velocity);
        CHECK(l.rider.position - from == c.velocity); // this frame already
        CHECK(l.rider.platformVelocity() == c.motion); // kept in the air
    }
}

TEST(what_isnt_carried)
{
    {
        Lift l; // a jump to a new place carries nobody
        l.frame({40, 0});
        CHECK(near(l.rider.globalPosition().x, 100));
    }
    {
        Lift l; // freed under the rider
        l.frame({1, 0});
        l.lift.removeFromParent();
        l.frame();
        l.frame();
        CHECK(!l.rider.isOnFloor());
    }
    {
        Lift l; // no moveAndSlide() this frame: climbing, or driven by an animation
        l.frame();
        l.lift.position.x += 1;
        l.endFrame();
        CHECK(near(l.rider.globalPosition().x, 100));
    }
    {
        Lift l; // the game puts the rider elsewhere after its move
        l.frame();
        l.rider.position = {300, 20};
        l.lift.position.x += 1;
        l.endFrame();
        CHECK(l.rider.globalPosition() == (Vector2{300, 20}));
    }
    {
        // A lift and a rider under one moving node: they move once.
        Node2D root, ship;
        StaticBody2D deck;
        CharacterBody2D rider;
        box(deck, {0, 4}, {20, 4});
        box(rider, {0, -8}, {4, 8});
        root.addChild(ship);
        ship.addChild(deck);
        ship.addChild(rider);
        SceneTree tree;
        tree.setRoot(root);
        for (int i = 0; i < 50; i++)
        {
            rider.velocity.y += 0.25;
            rider.moveAndSlide();
            ship.position += Vector2{1, i % 2 ? 1 : -1};
            tree.propagate();
            tree.physics().update();
        }
        CHECK(near(rider.position.x, 0) && near(rider.position.y, -8));
        CHECK(rider.isOnFloor() && rider.platformVelocity() == (Vector2{1, 1}));
    }
}

TEST(a_riders_children_move_with_it_before_the_overlap_pass)
{
    Lift l;
    Area2D hitbox, coin;
    box(hitbox, {0, 0}, {4, 8});
    hitbox.mask = 2;
    box(coin, {110, 92}, {4, 4}); // 2 px beyond the rider's side
    coin.layer = 2;
    l.rider.addChild(hitbox);
    l.root.addChild(coin);
    l.endFrame();
    CHECK(!l.tree.physics().isOverlapping(coin));
    l.frame({3, 0});
    CHECK(l.tree.physics().isOverlapping(coin));
    CHECK(hitbox.globalPosition() == l.rider.globalPosition());
}

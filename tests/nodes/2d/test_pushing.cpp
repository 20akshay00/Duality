// Tests for pushing (site/internals/physics.md, "Pushing"): characters that push those with a weight, rows and
// stacks of them, and what stands on a character that moves.

#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/2d/physics/static_body2d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, fx12 tolerance = 0.05) { return abs(a - b) <= tolerance; }

void box(CollisionObject2D &o, Vector2 at, Vector2 half)
{
    o.shape = CollisionShape::Rect;
    o.position = at;
    o.halfSize = half;
}

// Ground with its top at y = 100, a pusher 8x16 at x = 0, and crates of 16x16 that weigh 1, where a test puts them.
struct Yard
{
    static constexpr int CRATES = 6;
    Node2D root;
    StaticBody2D ground, wall;
    CharacterBody2D pusher, crates[CRATES];
    SceneTree tree;
    int count = 0;
    bool pusherFirst;

    explicit Yard(bool pusherFirstInFrame = true) : pusherFirst(pusherFirstInFrame)
    {
        box(ground, {0, 110}, {200, 10});
        box(wall, {1000, 90}, {10, 10});
        box(pusher, {0, 92}, {4, 8});
        pusher.pushStrength = 1;
        root.addChild(ground);
        root.addChild(wall);
        root.addChild(pusher);
        tree.setRoot(root);
    }
    CharacterBody2D &add(Vector2 at, fx12 weight = 1)
    {
        CharacterBody2D &c = crates[count++];
        box(c, at, {8, 8});
        c.weight = weight;
        root.addChild(c);
        return c;
    }
    static void fall(CharacterBody2D &c, fx12 walk = 0)
    {
        c.velocity.x = walk;
        c.velocity.y += 0.25;
        c.moveAndSlide();
    }
    void frame(fx12 walk = 0, Vector2 groundMotion = {})
    {
        if (pusherFirst)
            fall(pusher, walk);
        for (int i = 0; i < count; i++)
            fall(crates[i]);
        if (!pusherFirst)
            fall(pusher, walk);
        ground.position += groundMotion;
        tree.propagate();
        tree.physics().update();
    }
    void frames(int n, fx12 walk = 0)
    {
        for (int i = 0; i < n; i++)
            frame(walk);
    }
};

} // namespace

TEST(pushing_moves_the_crate_at_the_share_of_its_weight)
{
    for (const bool first : {true, false})
        for (const auto &[weight, speed] : {std::pair<fx12, fx12>{0.5, 1}, {1, 1}, {2, 0.5}, {4, 0.25}})
        {
            Yard y(first);
            CharacterBody2D &crate = y.add({12, 92}, weight); // touching
            y.frames(3);
            y.frames(40, 1);
            CHECK(near(crate.globalPosition().x, 12 + speed * 40, 0.1));
            CHECK(near(y.pusher.globalPosition().x, speed * 40, 0.1));
            CHECK(y.pusher.isOnWall() && y.pusher.isOnFloor() && crate.isOnFloor());
            CHECK(near(y.pusher.velocity.x, speed));
            y.frames(10);
            CHECK(near(crate.globalPosition().x, 12 + speed * 40, 0.1)); // it stops with the pusher
            CHECK(crate.pushedMotion() == Vector2{});
        }
}

TEST(pushing_needs_a_strength_and_a_weight)
{
    {
        Yard y;
        y.pusher.pushStrength = 0;
        y.add({20, 92});
        y.frames(40, 1);
        CHECK(near(y.crates[0].globalPosition().x, 20));
        CHECK(near(y.pusher.globalPosition().x, 8));
    }
    {
        Yard y;
        y.add({20, 92}, 0);
        y.frames(40, 1);
        CHECK(near(y.crates[0].globalPosition().x, 20));
    }
    {
        Yard y; // not from above: it stands on the crate
        y.add({0, 92});
        y.pusher.position = {0, 70};
        y.frames(40);
        CHECK(near(y.pusher.globalPosition().y, 76));
        CHECK(near(y.crates[0].globalPosition().y, 92));
    }
}

TEST(pushing_a_row)
{
    {
        Yard y; // two that touch weigh 2; the third joins over a gap
        y.add({12, 92});
        y.add({28, 92});
        y.frames(20, 1);
        CHECK(near(y.crates[0].globalPosition().x, 22, 0.1));
        CHECK(near(y.crates[1].globalPosition().x, 38, 0.1));
        CHECK(near(y.pusher.globalPosition().x, 10, 0.1));
    }
    {
        Yard y;
        y.pusher.pushStrength = 10;
        y.add({12, 92});
        y.add({38, 92}); // 10 px on
        y.frames(30, 1);
        CHECK(near(y.crates[0].globalPosition().x, 42, 0.1));
        CHECK(near(y.crates[1].globalPosition().x, 58, 0.1));
    }
    {
        Yard y; // four move, five don't
        y.pusher.pushStrength = 10;
        for (int i = 0; i < 5; i++)
            y.add({12 + 16 * i, 92});
        y.frames(30, 1);
        CHECK(near(y.pusher.globalPosition().x, 0));
        y.crates[4].position.y = 40; // and leaves the row
        y.frames(5, 1);
        CHECK(y.pusher.globalPosition().x > 3);
    }
}

TEST(pushing_stops_at_a_wall_and_goes_over_a_ledge)
{
    {
        Yard y;
        box(y.wall, {60, 90}, {10, 10}); // its face at 50
        y.pusher.pushStrength = 10;
        y.add({12, 92});
        y.add({28, 92});
        y.frames(80, 1.5);
        CHECK(near(y.crates[1].globalPosition().x, 42));
        CHECK(near(y.crates[0].globalPosition().x, 26));
        CHECK(near(y.pusher.globalPosition().x, 14));
        CHECK(near(y.pusher.velocity.x, 0));
        CHECK(!y.crates[0].crushed() && !y.crates[1].crushed());
    }
    Yard y;
    y.ground.halfSize.x = 30; // ends at x = 30
    y.add({12, 92});
    y.frames(27, 1);
    y.frames(30);
    CHECK(y.crates[0].globalPosition().y > 150);
    CHECK(near(y.pusher.globalPosition().y, 92));
}

TEST(pushing_up_a_slope_and_from_above_in_a_top_down_game)
{
    {
        Yard y; // the ground tilted 14 degrees, rising to the right
        y.ground.rotation = -1275;
        y.pusher.position = {-60, 90};
        y.add({-40, 85});
        y.frames(40);
        const Vector2 from = y.crates[0].globalPosition();
        y.frames(40, 1);
        const Vector2 moved = y.crates[0].globalPosition() - from;
        CHECK(moved.x > 20 && moved.y < -4);
        CHECK(y.crates[0].isOnFloor());
    }
    Node2D root;
    CharacterBody2D pusher, crate;
    box(pusher, {0, 0}, {4, 4});
    box(crate, {0, 20}, {8, 8});
    pusher.upDirection = crate.upDirection = {};
    pusher.pushStrength = crate.weight = 1;
    root.addChild(pusher);
    root.addChild(crate);
    SceneTree tree;
    tree.setRoot(root);
    for (int i = 0; i < 30; i++) // the crate has no script here
    {
        pusher.velocity = {0.25, 1};
        pusher.moveAndSlide();
        tree.propagate();
        tree.physics().update();
    }
    CHECK(near(crate.globalPosition().y, 42, 0.1));
    CHECK(near(crate.globalPosition().x, 0)); // only straight on
    CHECK(near(pusher.globalPosition().x, 7.5, 0.1)); // and it slid along
    CHECK(near(crate.pushedMotion().y, 1));
}

TEST(a_stack_rides_a_lift_and_what_pushes_it)
{
    // Three high, entered from the bottom up and from the top down.
    for (const bool bottomFirst : {true, false})
    {
        Yard y;
        y.pusher.position = {-30, 92};
        for (int i = 0; i < 3; i++)
            y.add({0, 92 - 16 * (bottomFirst ? i : 2 - i)});
        CharacterBody2D &bottom = y.crates[bottomFirst ? 0 : 2], &top = y.crates[bottomFirst ? 2 : 0];
        y.frames(5);
        bool together = true;
        for (int i = 0; i < 600; i++)
        {
            y.frame(0, i / 30 % 2 ? Vector2{-1, 2} : Vector2{1, -2});
            const fx12 ground = y.ground.globalPosition().y - 10;
            together = together && near(bottom.globalPosition().y, ground - 8) && near(top.globalPosition().y, ground - 40) &&
                       near(top.globalPosition().x, bottom.globalPosition().x) && top.isOnFloor() && !top.crushed();
        }
        CHECK(together);
        CHECK(near(bottom.globalPosition().x, 0, 0.2));

        // Pushed at the bottom, all three go.
        y.frames(60, 1);
        CHECK(bottom.globalPosition().x > 20);
        CHECK(near(top.globalPosition().x, bottom.globalPosition().x, 0.1));
        CHECK(near(top.globalPosition().y, 60));
        CHECK(near(top.platformVelocity().x, 1));
    }
}

TEST(a_character_without_a_weight_carries_nobody)
{
    Yard y;
    y.add({0, 76}, 1); // on the pusher's head
    y.frames(3);
    y.frames(6, 1);
    CHECK(near(y.crates[0].globalPosition().x, 0));
}

TEST(freeing_a_crate_under_another)
{
    Yard y;
    y.add({40, 92});
    y.add({40, 76});
    y.frames(5);
    y.crates[0].removeFromParent();
    Yard::fall(y.crates[1]);
    y.tree.propagate();
    CHECK(!y.crates[1].isOnFloor());
}
// Tests for the everyday maths of scripts: number_functions.h and the vectors' distances and steps.

#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/number_functions.h"
#include "tests/check.h"

#include <cmath>
#include <cstdlib>

// All of it works while compiling.
static_assert(clamp(5_fx, 0, 3) == 3 && clamp(-1, 0, 3) == 0 && clamp(1.5_fx, 0, 3) == 1.5_fx);
static_assert(moveToward(1_fx, 0, 0.25) == 0.75_fx && moveToward(0.1_fx, 0, 0.25) == 0 && moveToward(-5, 5, 3) == -2);
static_assert(lerp(10, 20, 0.5) == 15 && lerp(20, 10, 1) == 10);
static_assert(sign(-0.5_fx) == -1 && sign(0) == 0 && sign(7) == 1);

TEST(remap_and_inverse_lerp)
{
    CHECK(inverseLerp(10, 20, 15) == 0.5_fx);
    CHECK(inverseLerp(20, 10, 25) == -0.5_fx); // outside, on the near side
    CHECK(remap(5, 0, 20, 0, 100) == 25);
    CHECK(remap(20, 20, 200, 1, 0) == 1 && remap(200, 20, 200, 1, 0) == 0);
    // Exact where a rounded place in the range times 3000 would be off by most of a unit.
    CHECK(remap(1, 0, 3, 0, 3000) == 1000);
    CHECK_PANICS(inverseLerp(3, 3, 3));
    CHECK_PANICS(remap(1, 3, 3, 0, 1));
}

TEST(smoothstep_eases_between_its_ends)
{
    CHECK(smoothstep(10, 20, 5) == 0 && smoothstep(10, 20, 25) == 1);
    CHECK(smoothstep(10, 20, 15) == 0.5_fx);
    CHECK(smoothstep(10, 20, 11) < 0.1_fx);
}

TEST(wrap_goes_round)
{
    CHECK(wrap(256, 0, 256) == 0 && wrap(-1, 0, 256) == 255 && wrap(-513, 0, 256) == 255);
    CHECK(wrap(7, 5, 8) == 7 && wrap(8, 5, 8) == 5 && wrap(4, 5, 8) == 7);
    CHECK(wrap(-0.5_fx, 0, 256) == 255.5_fx);
    CHECK_PANICS(wrap(1, 3, 3));
}

TEST(angles_turn_the_short_way)
{
    CHECK(degrees(90) == 8192 && degrees(-90) == -8192 && degrees(360) == 32768);
    CHECK(degrees(1) == 91); // 91.02
    CHECK(angleDifference(degrees(350), degrees(10)) == angleDifference(0, degrees(20)) + 1 ||
          std::abs(angleDifference(degrees(350), degrees(10)) - degrees(20)) <= 1);
    CHECK(angleDifference(0, 16384) == -16384 && angleDifference(0, 16383) == 16383);
    CHECK(angleDifference(0, 3 * 32768 + 100) == 100); // angles that went round
    CHECK(lerpAngle(32000, 1232, 0.5) == 33000);       // through the full turn
    CHECK(rotateToward(100, 32700, 50) == 50);
    CHECK(rotateToward(100, 80, 50) == 80); // not past it
}

TEST(vector2_steps_and_directions)
{
    CHECK((Vector2{0, 0}.distanceTo({3, 4}) == 5));
    CHECK((Vector2{1, 1}.directionTo({1, 9}) == Vector2::DOWN));
    CHECK((Vector2{1, 1}.directionTo({1, 1}) == Vector2::ZERO));
    CHECK((Vector2{0, 0}.lerp({10, -20}, 0.5) == Vector2{5, -10}));
    CHECK((Vector2{0, 0}.moveToward({3, 4}, 10) == Vector2{3, 4}));
    CHECK((Vector2{0, 0}.moveToward({30, 40}, 5) == Vector2{3, 4}));
    CHECK((Vector2{30, 40}.limitLength(5) == Vector2{3, 4}) && (Vector2{3, 4}.limitLength(5) == Vector2{3, 4}));
    CHECK((Vector2{-5, 300}.clamp({8, 8}, {248, 184}) == Vector2{8, 184}));
    CHECK(Vector2::RIGHT.orthogonal() == Vector2::UP);
    CHECK(Vector2::RIGHT.angle() == 0 && Vector2::DOWN.angle() == 8192);
    CHECK(Vector2::RIGHT.angleTo(Vector2::UP) == -8192);
    CHECK((Vector2{10, 10}.angleToPoint({10, 20}) == 8192));
    CHECK(Vector2::fromAngle(8192) == Vector2::DOWN);
}

TEST(a_short_step_along_a_long_way_keeps_its_length)
{
    // 1 / 500 as an fx12 is 8 / 4096, 2.4% short: the steps multiply first instead.
    const Vector2 p = Vector2{0, 0}.moveToward({300, 400}, 1);
    CHECK(std::abs((p - Vector2{0.6, 0.8}).x.raw()) <= 1 && std::abs((p - Vector2{0.6, 0.8}).y.raw()) <= 1);
    const Vector3 q = Vector3{0, 0, 0}.moveToward({300, 0, 400}, 1);
    CHECK(std::abs((q - Vector3{0.6, 0, 0.8}).x.raw()) <= 1 && std::abs((q - Vector3{0.6, 0, 0.8}).z.raw()) <= 1);

    // It arrives, in as many steps as it should take.
    Vector2 at{0, 0};
    int steps = 0;
    while (at != Vector2{300, 400} && steps < 1000)
        at = at.moveToward({300, 400}, 1), steps++;
    CHECK(steps >= 500 && steps <= 501);
}

TEST(vector3_steps_and_directions)
{
    CHECK((Vector3{1, 1, 1}.directionTo({1, 1, -4}) == Vector3::FORWARD));
    CHECK((Vector3{0, 0, 0}.moveToward({0, 3, 4}, 10) == Vector3{0, 3, 4}));
    CHECK((Vector3{0, 30, 40}.limitLength(5) == Vector3{0, 3, 4}));
    CHECK((Vector3{-1, 5, 2}.clamp({0, 0, 0}, {3, 3, 3}) == Vector3{0, 3, 2}));
}

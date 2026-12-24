// Tests for core/math/convex_polygon: orientation and convexity, Minkowski sums
// (worked by hand).

#include "duality/core/math/geometry/convex_polygon.h"
#include "tests/check.h"

namespace {

// A 45-degree slope in a 16 px tile at the origin: rising to the right, solid below
// the line from (0, 16) to (16, 0). Listed clockwise on the screen (positive area).
Vector2 slope[3] = {{0, 16}, {16, 0}, {16, 16}};

} // namespace

TEST(polygon_orientation_and_convexity)
{
    Vector2 p[3] = {{0, 16}, {16, 16}, {16, 0}}; // counter-clockwise on the screen
    CHECK(orientPolygon(p, 3) && p[0] == (Vector2{16, 0}) && p[2] == (Vector2{0, 16})); // reversed
    Vector2 dent[4] = {{0, 0}, {16, 0}, {8, 4}, {8, 16}};
    CHECK(!orientPolygon(dent, 4)); // not convex
    Vector2 twice[3] = {{0, 0}, {1, 0}, {0, 0}};
    CHECK(!orientPolygon(twice, 3));
    Vector2 capsule[2] = {{0, 0}, {10, 0}};
    CHECK(orientPolygon(capsule, 2));
}

TEST(minkowski_sum_of_a_slope_and_a_box)
{
    // The slope grown by a box of half size 4 (its corners -4..4): a pentagon.
    Vector2 box[4] = {{-4, -4}, {4, -4}, {4, 4}, {-4, 4}};
    CHECK(orientPolygon(box, 4));
    Vector2 s[3] = {slope[0], slope[1], slope[2]};
    CHECK(orientPolygon(s, 3));
    Vector2 sum[MAX_SUM_POINTS];
    const int n = minkowskiSum(s, 3, box, 4, sum);
    CHECK(n == 5);
    // Its points (in some rotation): the slope's corners pushed out by the box.
    const Vector2 expected[5] = {{-4, 12}, {12, -4}, {20, -4}, {20, 20}, {-4, 20}};
    int found = 0;
    for (const Vector2 &e : expected)
        for (int i = 0; i < n; i++)
            found += sum[i] == e;
    CHECK(found == 5);
    // A point is a shift.
    Vector2 dot[1] = {{100, 50}};
    CHECK(minkowskiSum(s, 3, dot, 1, sum) == 3 && sum[0] == (Vector2{100, 66}));
}

TEST(polygon_contains_beyond_a_capsule_end)
{
    // A capsule from (0, -10) to (0, 10), radius 12. Beyond its end, diagonally, the end
    // cap's flat face is the deepest of the four, but the point is 14.2 px from the end:
    // outside. 11.4 px from the end: inside.
    Vector2 capsule[2] = {{0, -10}, {0, 10}};
    CHECK(!polygonContains({9, 21}, capsule, 2, 12));
    CHECK(polygonContains({3, 21}, capsule, 2, 12));
    CHECK(!polygonContains({0, 22}, capsule, 2, 12));
    CHECK(polygonContains({0, 21}, capsule, 2, 12));
}

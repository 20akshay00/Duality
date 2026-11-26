// Tests for core/math/sweep: a moving point against rounded boxes, with answers
// worked out by hand.

#include "duality/core/math/sweep.h"
#include "tests/check.h"

namespace {

// |a - b| <= tolerance, in fx12 raw units (1/4096 px).
bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector2 a, Vector2 b, int tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }

constexpr int T = 3;       // t: a few 1/4096 of the motion
constexpr int N = 4096 / 100; // normals: within 0.01

} // namespace

TEST(sweep_hits_a_rectangle_face)
{
    // Box x in [90, 110]: a point from x = 0 moving 200 px meets it at 90, t = 0.45.
    const RoundedBox box{{100, 0}, {10, 10}, 0};
    SweepHit hit;
    CHECK(sweepPoint({0, 0}, {200, 0}, box, hit));
    CHECK(near(hit.t, fx12::fromRaw(1843), T)); // 0.45 * 4096 = 1843.2
    CHECK(hit.normal == (Vector2{-1, 0}));

    CHECK(sweepPoint({100, -50}, {0, 100}, box, hit)); // from above: the top face, y = -10
    CHECK(near(hit.t, fx12::fromRaw(4096 * 40 / 100), T) && hit.normal == (Vector2{0, -1}));

    CHECK(!sweepPoint({0, 0}, {80, 0}, box, hit));   // stops short
    CHECK(!sweepPoint({0, 11}, {200, 0}, box, hit)); // passes above
    CHECK(!sweepPoint({0, 0}, {-200, 0}, box, hit)); // moves away
}

TEST(sweep_hits_a_circle_off_centre)
{
    // A circle of radius 10 at (100, 0); a point along y = 6 meets it where
    // x = 100 - sqrt(100 - 36) = 92, t = 0.46, normal (-8, 6) / 10.
    const RoundedBox circle{{100, 0}, {}, 10};
    SweepHit hit;
    CHECK(sweepPoint({0, 6}, {200, 0}, circle, hit));
    CHECK(near(hit.t, fx12::fromRaw(1884), T)); // 0.46 * 4096 = 1884.2
    CHECK(near(hit.normal, Vector2{fx12::fromRaw(-3277), fx12::fromRaw(2458)}, N));
    CHECK(!sweepPoint({0, 10}, {200, 0}, circle, hit) || hit.t > fx12::fromRaw(2000)); // grazing at most
    CHECK(!sweepPoint({0, 11}, {200, 0}, circle, hit));
}

TEST(sweep_rounded_corner_hits_and_misses)
{
    // A 20x20 box grown by 5: each corner is a quarter circle of radius 5 around a
    // corner of the 20x20 box (y points down).
    const RoundedBox box{{100, 0}, {10, 10}, 5};
    SweepHit hit;
    // Along y = 14, from the left: the bottom-left corner's circle (90, 10), 4 below
    // its centre: x = 90 - sqrt(25 - 16) = 87, t = 0.435.
    CHECK(sweepPoint({0, 14}, {200, 0}, box, hit));
    CHECK(near(hit.t, fx12::fromRaw(1782), T)); // 0.435 * 4096 = 1781.8
    CHECK(near(hit.normal, Vector2{fx12::fromRaw(-2458), fx12::fromRaw(3277)}, N)); // (-3, 4) / 5

    // Diagonally through the bottom-right corner square, past the quarter circle:
    // enters the outer box at (115, 14), 5 right and 4 below the corner's centre,
    // heading (-1, +1): it never comes within 5 of (110, 10).
    CHECK(!sweepPoint({118, 11}, {-20, 20}, box, hit));
    // The same line, 2 px further in, does touch it.
    CHECK(sweepPoint({116, 11}, {-20, 20}, box, hit));
}

TEST(sweep_from_inside_blocks_only_further_in)
{
    const RoundedBox box{{100, 0}, {10, 10}, 0};
    SweepHit hit;
    CHECK(sweepPoint({91, 0}, {5, 0}, box, hit)); // 1 px inside the left face, going in
    CHECK(hit.t == 0 && hit.normal == (Vector2{-1, 0}));
    CHECK(!sweepPoint({91, 0}, {-5, 0}, box, hit));                    // going out: free
    CHECK(!sweepPoint({91, 0}, {5, 0}, box, hit, StartInside::Ignore)); // a ray ignores it
}

TEST(sweep_slides_along_a_surface)
{
    // A point resting on a floor's top face (y = 90) moves along it freely; any
    // downward part is blocked at once, with the floor's normal.
    const RoundedBox floor{{0, 100}, {100, 10}, 0};
    SweepHit hit;
    CHECK(!sweepPoint({0, 90}, {10, 0}, floor, hit));
    CHECK(sweepPoint({0, 90}, {10, 5}, floor, hit));
    CHECK(hit.t == 0 && hit.normal == (Vector2{0, -1}));
    CHECK(!sweepPoint({0, 90}, {10, -5}, floor, hit)); // lifting off
}

TEST(sweep_doesnt_tunnel_through_thin_walls)
{
    // A 2 px wall, a 300 px step: the whole path is tested, not just its end.
    const RoundedBox wall{{150, 0}, {1, 100}, 0};
    SweepHit hit;
    CHECK(sweepPoint({0, 0}, {300, 0}, wall, hit));
    CHECK(near(hit.t, fx12::fromRaw(4096 * 149 / 300), T));
}

// --- Convex polygons (13d) ----------------------------------------------------------------

namespace {

// A 45-degree slope in a 16 px tile at the origin: rising to the right, solid below
// the line from (0, 16) to (16, 0). Listed clockwise on the screen (positive area).
Vector2 slope[3] = {{0, 16}, {16, 0}, {16, 16}};
constexpr fx12 R = fx12::fromRaw(2896); // 1 / sqrt(2) in fx12 (0.7071 * 4096)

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

TEST(sweep_lands_on_a_slope)
{
    Vector2 s[3] = {slope[0], slope[1], slope[2]};
    orientPolygon(s, 3);
    SweepHit hit;
    // Straight down at x = 8 from y = -10: the slope's surface there is y = 8, t = 18 / 40.
    CHECK(sweepPointPolygon({8, -10}, {0, 40}, s, 3, 0, hit));
    CHECK(near(hit.t, fx12::fromRaw(4096 * 18 / 40), T));
    CHECK(near(hit.normal, Vector2{-R, -R}, N));
    // From the right at y = 4: the vertical face x = 16, normal (1, 0).
    CHECK(sweepPointPolygon({40, 4}, {-40, 0}, s, 3, 0, hit) && hit.normal == (Vector2{1, 0}));
    CHECK(near(hit.t, fx12::fromRaw(4096 * 24 / 40), T));
    // Grown by a radius of 2: the surface is 2 px further out along the normal; at
    // x = 8 it is 2 * sqrt(2) higher, y = 8 - 2.83.
    CHECK(sweepPointPolygon({8, -10}, {0, 40}, s, 3, 2, hit));
    CHECK(near(hit.t, fx12::fromRaw(int32_t(4096 * (18 - 2.828) / 40)), 8));
    // Past the top corner (16, 0) from above-right, grown by 2: the corner's circle.
    CHECK(sweepPointPolygon({17, -10}, {0, 40}, s, 3, 2, hit));
    // Circle (16, 0) r 2: at x = 17, y = -sqrt(3) = -1.732; t = (10 - 1.732) / 40.
    CHECK(near(hit.t, fx12::fromRaw(int32_t(4096 * (10 - 1.732) / 40)), 8));
    CHECK(near(hit.normal, Vector2{fx12::fromRaw(2048), fx12::fromRaw(-3547)}, N)); // (0.5, -0.866)
    // Misses: beside it, too short, moving away.
    CHECK(!sweepPointPolygon({20, -10}, {0, 40}, s, 3, 0, hit));
    CHECK(!sweepPointPolygon({8, -10}, {0, 10}, s, 3, 0, hit));
    CHECK(!sweepPointPolygon({8, -10}, {0, -10}, s, 3, 0, hit));
}

TEST(sweep_slides_from_a_floor_onto_a_slope)
{
    // A box (half 4) sliding right along a floor at y = 16 (its centre at y = 12)
    // meets the slope's foot exactly at a corner of the sum: the slope face wins the
    // tie over the sum's vertical face, so the box climbs instead of stopping.
    Vector2 box[4] = {{-4, -4}, {4, -4}, {4, 4}, {-4, 4}};
    Vector2 s[3] = {slope[0], slope[1], slope[2]};
    orientPolygon(box, 4);
    orientPolygon(s, 3);
    Vector2 negBox[4];
    for (int i = 0; i < 4; i++)
        negBox[i] = -box[i];
    orientPolygon(negBox, 4);
    Vector2 sum[MAX_SUM_POINTS];
    const int n = minkowskiSum(s, 3, negBox, 4, sum);
    SweepHit hit;
    CHECK(sweepPointPolygon({-20, 12}, {32, 0}, sum, n, 0, hit));
    CHECK(near(hit.t, fx12::fromRaw(4096 / 2), T)); // at x = -4
    CHECK(near(hit.normal, Vector2{-R, -R}, N));
}

TEST(sweep_polygon_starting_inside_or_touching)
{
    Vector2 s[3] = {slope[0], slope[1], slope[2]};
    orientPolygon(s, 3);
    SweepHit hit;
    // On the surface at (8, 8): blocked moving down into it, free moving along or out.
    CHECK(sweepPointPolygon({8, 8}, {0, 4}, s, 3, 0, hit) && hit.t == 0 && near(hit.normal, Vector2{-R, -R}, N));
    CHECK(!sweepPointPolygon({8, 8}, {4, -4}, s, 3, 0, hit));
    CHECK(!sweepPointPolygon({8, 8}, {-4, -4}, s, 3, 0, hit));
    // 1 px below the surface (inside): blocked, and how deep it is.
    CHECK(sweepPointPolygon({8, 9}, {0, 4}, s, 3, 0, hit) && near(hit.depth, R, 8));
    CHECK(!sweepPointPolygon({8, 9}, {0, 4}, s, 3, 0, hit, StartInside::Ignore));
    // Containment: strict.
    CHECK(polygonContains({12, 12}, s, 3, 0) && !polygonContains({8, 8}, s, 3, 0) && !polygonContains({4, 4}, s, 3, 0));
    CHECK(polygonContains({17, 17}, s, 3, 2) && !polygonContains({18, 18}, s, 3, 2)); // the corner's circle
}

TEST(sweep_capsule)
{
    // A capsule from (0, 0) to (20, 0), radius 4: a point falling at x = 10 meets
    // its side at y = -4; at x = 22 its end cap, y = -sqrt(16 - 4) = -3.46.
    Vector2 c[2] = {{0, 0}, {20, 0}};
    SweepHit hit;
    CHECK(sweepPointPolygon({10, -20}, {0, 40}, c, 2, 4, hit));
    CHECK(near(hit.t, fx12::fromRaw(4096 * 16 / 40), T) && near(hit.normal, Vector2{0, -1}, N));
    CHECK(sweepPointPolygon({22, -20}, {0, 40}, c, 2, 4, hit));
    CHECK(near(hit.t, fx12::fromRaw(int32_t(4096 * (20 - 3.464) / 40)), 8));
    CHECK(!sweepPointPolygon({25, -20}, {0, 40}, c, 2, 4, hit));
}

TEST(sweep_box_slides_along_a_row_of_boxes)
{
    // Two boxes side by side (x 0..16 and 16..32, y 0..16); a point at y = 0 (on
    // their top) moving right doesn't catch on the seam at x = 16.
    SweepHit hit;
    CHECK(!sweepPoint({4, 0}, {20, 0}, RoundedBox{{24, 8}, {8, 8}, 0}, hit));
}

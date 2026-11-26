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

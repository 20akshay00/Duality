// Tests for core/math/geometry/evenly_spaced_curve (docs/game-features-plan.md, F4): straight chains with
// known lengths, a quarter-circle Bezier, the capacity cap, and 3D.

#include "duality/core/math/geometry/evenly_spaced_curve.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, fx12 tolerance) { return (a - b) <= tolerance && (b - a) <= tolerance; }
bool near(Vector2 a, Vector2 b, fx12 tolerance) { return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance); }

using Curve2 = EvenlySpacedCurve<Vector2, 128>;

} // namespace

TEST(curve_straight_lines_are_measured_and_spaced_evenly)
{
    // An L: 100 px right, then 60 px down. Zero handles: straight segments.
    const Vector2 points[] = {{0, 0}, {100, 0}, {100, 60}};
    const Vector2 none[3] = {};
    Curve2 c;
    c.sample(points, none, none, 3, 4);
    CHECK(near(c.length(), 160, fx12::fromRaw(8)));
    CHECK(c.count() == 41); // 160 / 4 = 40 gaps
    CHECK(near(c.spacing(), 4, fx12::fromRaw(8)));
    CHECK(near(c.positionAt(50), {50, 0}, fx12::fromRaw(64)));
    CHECK(near(c.positionAt(130), {100, 30}, fx12::fromRaw(64)));
    CHECK(c.positionAt(-5) == (Vector2{0, 0}));     // clamped at the start
    CHECK(c.positionAt(1000) == (Vector2{100, 60})); // and at the end
    CHECK(c.at(c.count() - 1) == (Vector2{100, 60})); // the last sample is the last point exactly
    const Vector2 down = c.directionAt(130);
    CHECK(down.x == 0 && down.y > 0);
}

TEST(curve_bezier_quarter_circle_has_the_arc_length)
{
    // The usual cubic for a quarter circle of radius 100: handles 0.5523 * r along the tangents.
    // Length pi/2 * 100 = 157.08; every sample lies on the circle (within the cubic's 0.03% error).
    const Vector2 points[] = {{100, 0}, {0, 100}};
    const Vector2 ins[] = {{}, {fx12(55.23), 0}};
    const Vector2 outs[] = {{0, fx12(55.23)}, {}};
    Curve2 c;
    c.sample(points, ins, outs, 2, 2);
    CHECK(near(c.length(), fx12(157.08), fx12(0.3)));
    for (int i = 0; i < c.count(); i++)
        CHECK(near(c.at(i).length(), 100, fx12(0.3)));
    // Evenly spaced: neighbours are all the same distance apart.
    for (int i = 0; i + 1 < c.count(); i++)
        CHECK(near((c.at(i + 1) - c.at(i)).length(), c.spacing(), fx12(0.05)));
}

TEST(curve_spacing_widens_when_capacity_runs_out)
{
    const Vector2 points[] = {{0, 0}, {1000, 0}};
    const Vector2 none[2] = {};
    EvenlySpacedCurve<Vector2, 11> c;
    c.sample(points, none, none, 2, 4); // 4 px would need 251 points
    CHECK(c.count() == 11);
    CHECK(near(c.spacing(), 100, fx12::fromRaw(8)));
    CHECK(near(c.positionAt(250), {250, 0}, fx12::fromRaw(64)));
}

TEST(curve_with_fewer_than_two_points)
{
    Curve2 c;
    c.sample(nullptr, nullptr, nullptr, 0, 4);
    CHECK(c.count() == 0 && c.positionAt(10) == (Vector2{}) && c.length() == 0);
    const Vector2 one[] = {{5, 7}}, none[1] = {};
    c.sample(one, none, none, 1, 4);
    CHECK(c.count() == 1 && c.positionAt(10) == (Vector2{5, 7}) && c.directionAt(0) == (Vector2{}));
    const Vector2 same[] = {{5, 7}, {5, 7}}, none2[2] = {};
    c.sample(same, none2, none2, 2, 4); // zero length
    CHECK(c.positionAt(3) == (Vector2{5, 7}));
}

TEST(curve_works_in_3d)
{
    const Vector3 points[] = {{0, 0, 0}, {0, 3, 4}}; // length 5
    const Vector3 none[2] = {};
    EvenlySpacedCurve<Vector3, 64> c;
    c.sample(points, none, none, 2, fx12(0.25));
    CHECK(near(c.length(), 5, fx12::fromRaw(8)));
    CHECK(c.count() == 21);
    const Vector3 mid = c.positionAt(fx12(2.5));
    CHECK(near(mid.y, fx12(1.5), fx12::fromRaw(16)) && near(mid.z, 2, fx12::fromRaw(16)));
}

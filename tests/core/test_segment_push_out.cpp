// Tests for core/math/geometry/segment_push_out: cases worked out by hand, and random triangles against
// rounded_core's exact distance.

#include "duality/core/math/geometry/rounded_core.h"
#include "duality/core/math/geometry/segment_push_out.h"
#include "tests/check.h"

#include <cstdint>

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector3 a, Vector3 b, int tolerance)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}
constexpr int MM = 4096 / 500; // within 2 mm
constexpr int N = 4096 / 100;  // normals: within 0.01

struct Triangle
{
    Vector3 c[3], normals[2];
    fx12 offset;
    Triangle(Vector3 a, Vector3 b, Vector3 d) : c{a, b, d}
    {
        coreNormals(c, TRIANGLE_TOPOLOGY, a, normals);
        offset = normals[0].dot(a);
    }
    ConvexCore core() const { return {c, normals, 3, &TRIANGLE_TOPOLOGY}; }
    bool push(Vector3 a, Vector3 b, fx12 radius, PushOut &out) const
    {
        return pushOutOfTriangle(a, b, radius, c, normals[0], offset, out);
    }
};

// A floor triangle at y = 0 covering x and z from 0 to 4 (normal up).
const Triangle FLOOR{{0, 0, 0}, {0, 0, 4}, {4, 0, 0}};

} // namespace

TEST(push_out_of_a_triangle_face_edge_and_corner)
{
    PushOut p;
    // A capsule standing on the face, 0.1 into it: straight up.
    CHECK(FLOOR.push({1, 0.4, 1}, {1, 1.4, 1}, 0.5, p));
    CHECK(near(p.normal, Vector3::UP, N) && near(p.depth, 0.1, MM) && near(p.point, {1, 0, 1}, MM));
    // Under it: straight down (the triangle has two sides).
    CHECK(FLOOR.push({1, -0.4, 1}, {1, -1.4, 1}, 0.5, p));
    CHECK(near(p.normal, -Vector3::UP, N) && near(p.depth, 0.1, MM));
    // Out of reach above, and beside it.
    CHECK(!FLOOR.push({1, 0.6, 1}, {1, 1.6, 1}, 0.5, p));
    CHECK(!FLOOR.push({-1, 0.4, 1}, {-1, 1.4, 1}, 0.5, p));
    // Lying past the edge x = 0, its side 0.3 from it: out along -x.
    CHECK(FLOOR.push({-0.3, 0, 1}, {-0.3, 0, 2}, 0.5, p));
    CHECK(near(p.normal, Vector3{-1, 0, 0}, N) && near(p.depth, 0.2, MM) && near(p.point, {0, 0, 1}, MM));
    // A ball beside the corner (0, 0, 0), 0.3 away along -x and -z together.
    const fx12 d = fx12(0.3) * fx12(0.7071);
    CHECK(FLOOR.push({-d, 0, -d}, {-d, 0, -d}, 0.5, p));
    CHECK(near(p.depth, 0.2, MM) && near(p.point, {}, MM));
    // Pushed through it, the middle above: out upwards past its lower end.
    CHECK(FLOOR.push({1, -0.2, 1}, {1, 0.8, 1}, 0.5, p));
    CHECK(near(p.normal, Vector3::UP, N) && near(p.depth, 0.7, MM));
}

TEST(push_out_of_segments_boxes_and_planes)
{
    PushOut p;
    // Two upright capsules side by side, axes 0.8 apart, radii 0.5 together: 0.2 apart.
    CHECK(pushOutOfSegment({0.8, 0, 0}, {0.8, 1, 0}, 1, {0, -0.5, 0}, {0, 0.5, 0}, p));
    CHECK(near(p.normal, Vector3{1, 0, 0}, N) && near(p.depth, 0.2, MM));
    // A sphere's centre over a point: up.
    CHECK(pushOutOfSegment({0, 0.9, 0}, {0, 0.9, 0}, 1, {}, {}, p) && near(p.normal, Vector3::UP, N));

    // A box of half size 1 turned about nothing; a ball 0.4 beyond its +x face.
    const Vector3 axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const fx12 half[3] = {1, 1, 1};
    CHECK(pushOutOfBox({1.4, 0.2, 0}, {1.4, 0.2, 0}, 0.5, {}, axis, half, p));
    CHECK(near(p.normal, Vector3{1, 0, 0}, N) && near(p.depth, 0.1, MM) && near(p.point, {1, 0.2, 0}, MM));
    // A capsule lying over its top, its axis 0.3 above: up. And one whose end is inside: out the top.
    CHECK(pushOutOfBox({-2, 1.3, 0}, {2, 1.3, 0}, 0.5, {}, axis, half, p));
    CHECK(near(p.normal, Vector3::UP, N) && near(p.depth, 0.2, MM));
    CHECK(pushOutOfBox({0.2, 0.9, 0}, {0.2, 2, 0}, 0.5, {}, axis, half, p));
    CHECK(near(p.normal, Vector3::UP, N) && near(p.depth, 0.6, MM));
    CHECK(!pushOutOfBox({0, 1.6, 0}, {0, 3, 0}, 0.5, {}, axis, half, p));

    // A plane through y = 1: a capsule whose lower end is 0.3 above it.
    CHECK(pushOutOfPlane({0, 1.3, 0}, {0, 2.3, 0}, 0.5, {0, 1, 0}, Vector3::UP, p));
    CHECK(near(p.depth, 0.2, MM) && near(p.point, {0, 1, 0}, MM));
    CHECK(!pushOutOfPlane({0, 1.5, 0}, {0, 2.5, 0}, 0.5, {0, 1, 0}, Vector3::UP, p));
}

TEST(push_out_of_triangles_matches_the_exact_distance)
{
    // Random triangles and capsules (or balls) within 2 m of the origin: wherever the exact distance
    // says they overlap, the push has that depth, and moving out by it leaves them just touching.
    uint32_t seed = 12345;
    auto next = [&](fx12 range) {
        seed = seed * 1664525u + 1013904223u;
        return fx12::fromRaw(int32_t((seed >> 8) % uint32_t(range.raw() * 2 + 1)) - range.raw());
    };
    auto point = [&](fx12 range) { return Vector3{next(range), next(range), next(range)}; };
    const fx12 radius = 0.5;
    int overlaps = 0, wrong = 0;
    for (int i = 0; i < 20000; i++)
    {
        const Triangle t(point(2), point(2), point(2));
        if (t.normals[0] == Vector3{} || (t.c[1] - t.c[0]).cross(t.c[2] - t.c[0]).length() < fx12(0.05))
            continue; // too thin for its normal to be steady
        const Vector3 a = point(2), b = i % 4 == 0 ? a : a + point(1);
        Vector3 normal;
        const fx12 exact = coreSegmentDistance(t.core(), a, b, normal);
        PushOut p;
        const bool pushed = t.push(a, b, radius, p);
        if (exact <= fx12::fromRaw(4) || near(exact, radius, MM))
            continue; // through it (pushed out by the nearer side, its own rule), or touching
        if (exact > radius)
        {
            wrong += pushed;
            continue;
        }
        overlaps++;
        // The direction is rounded from the nearest points' difference: over a gap of a few cm it is a
        // few percent off. moveAndSlide's steps keep its gaps over half the radius.
        const Vector3 shift = p.normal * p.depth;
        const fx12 after = coreSegmentDistance(t.core(), a + shift, b + shift, normal);
        wrong += !pushed || !near(p.depth, radius - exact, MM) || (exact > fx12(0.1) && !near(after, radius, MM));
    }
    CHECK(overlaps > 1000);
    CHECK(wrong == 0);
}

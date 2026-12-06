// Tests for core/math/geometry/rounded_core: spheres and capsules cast against cores grown by a
// radius, with answers worked out by hand (metres).

#include "duality/core/math/geometry/rounded_core.h"
#include "tests/check.h"

namespace {

bool near(fx12 a, fx12 b, int tolerance) { return (a - b).raw() <= tolerance && (b - a).raw() <= tolerance; }
bool near(Vector3 a, Vector3 b, int tolerance)
{
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}

constexpr int T = 8;          // t: a few 1/4096 of the motion
constexpr int N = 4096 / 100; // normals: within 0.01

// A box with its normals, as the physics nodes build one.
struct Box
{
    Vector3 corners[8], normals[6];
    Box(Vector3 centre, Vector3 hx, Vector3 hy, Vector3 hz)
    {
        boxCorners(centre, hx, hy, hz, corners);
        coreNormals(corners, BOX_TOPOLOGY, centre, normals);
    }
    Box(Vector3 centre, fx12 half) : Box(centre, {half, 0, 0}, {0, half, 0}, {0, 0, half}) {}
    ConvexCore core() const { return {corners, normals, 8, &BOX_TOPOLOGY}; }
};

ConvexCore pointCore(const Vector3 &p) { return {&p, nullptr, 1, &POINT_TOPOLOGY}; }

} // namespace

TEST(sphere_meets_sphere)
{
    // Radii 0.5 + 0.5 round (3, 0, 0): a centre moving 4 m along x touches at x = 2, t = 0.5.
    const Vector3 centre{3, 0, 0};
    CastHit3D hit;
    CHECK(castPointCore({0, 0, 0}, {4, 0, 0}, pointCore(centre), 1, hit));
    CHECK(near(hit.t, 0.5, T) && near(hit.normal, Vector3{-1, 0, 0}, N));
    CHECK(!castPointCore({0, 0, 0}, {1.9, 0, 0}, pointCore(centre), 1, hit)); // stops short
    CHECK(!castPointCore({0, 1.01, 0}, {4, 0, 0}, pointCore(centre), 1, hit)); // passes above
}

TEST(sphere_meets_box_face_edge_and_corner)
{
    // Box half 0.5 round (2, 0, 0); a sphere of 0.5 moving 4 m along x.
    const Box box({2, 0, 0}, 0.5);
    CastHit3D hit;
    // Face x = 1.5: the centre stops at x = 1, t = 0.25.
    CHECK(castPointCore({0, 0, 0}, {4, 0, 0}, box.core(), 0.5, hit));
    CHECK(near(hit.t, 0.25, T) && near(hit.normal, Vector3{-1, 0, 0}, N));
    // 0.3 over the top face: the top edge's cylinder, at x = 1.5 - sqrt(0.25 - 0.09) = 1.1, t = 0.275,
    // normal (-0.4, 0.3, 0) / 0.5.
    CHECK(castPointCore({0, 0.8, 0}, {4, 0, 0}, box.core(), 0.5, hit));
    CHECK(near(hit.t, 0.275, T) && near(hit.normal, Vector3{-0.8, 0.6, 0}, N));
    // 0.3 over and 0.3 beside: the corner's sphere, at x = 1.5 - sqrt(0.07), t = 0.30886.
    CHECK(castPointCore({0, 0.8, 0.8}, {4, 0, 0}, box.core(), 0.5, hit));
    CHECK(near(hit.t, 0.30886, T) && near(hit.normal, Vector3{-0.52915, 0.6, 0.6}, N));
    CHECK(!castPointCore({0, 1.01, 0}, {4, 0, 0}, box.core(), 0.5, hit));    // passes over
    CHECK(!castPointCore({0, 0.8, 0.95}, {4, 0, 0}, box.core(), 0.5, hit));  // passes the corner
}

TEST(sphere_resting_on_a_box_slides_and_leaves)
{
    const Box box({0, 0, 0}, 0.5);
    CastHit3D hit;
    // On the top face (centre 0.5 over it): sliding along or lifting off is free.
    CHECK(!castPointCore({0, 1, 0}, {1, 0, 0}, box.core(), 0.5, hit));
    CHECK(!castPointCore({0, 1, 0}, {0, 1, 0}, box.core(), 0.5, hit));
    // Pressing down is blocked at once.
    CHECK(castPointCore({0, 1, 0}, {0.5, -1, 0}, box.core(), 0.5, hit));
    CHECK(hit.t == 0 && near(hit.normal, Vector3::UP, N));
    // A ray starting inside sees nothing (Godot's hit_from_inside = false).
    CHECK(!castPointCore({0, 0, 0}, {2, 0, 0}, box.core(), 0, hit, StartInside::Ignore));
    // Inside, the distance is negative: 0.2 under the top face.
    Vector3 nearest, normal;
    CHECK(near(coreDistance(box.core(), {0, 0.3, 0}, nearest, normal), -0.2, 2));
    CHECK(near(normal, Vector3::UP, N));
}

TEST(sphere_meets_a_triangle_from_either_side)
{
    const Vector3 corners[3] = {{-1, 0, -1}, {1, 0, -1}, {0, 0, 1}};
    Vector3 normals[2];
    coreNormals(corners, TRIANGLE_TOPOLOGY, {}, normals);
    const ConvexCore tri{corners, normals, 3, &TRIANGLE_TOPOLOGY};
    CastHit3D hit;
    // Radius 0.25 from 1 m over, moving 2 m down: contact at y = 0.25, t = 0.375.
    CHECK(castPointCore({0, 1, 0}, {0, -2, 0}, tri, 0.25, hit));
    CHECK(near(hit.t, 0.375, T) && near(hit.normal, Vector3::UP, N));
    CHECK(castPointCore({0, -1, 0}, {0, 2, 0}, tri, 0.25, hit));
    CHECK(near(hit.t, 0.375, T) && near(hit.normal, Vector3::DOWN, N));
    // Sliding across the flat triangle at rest on it: nothing.
    CHECK(!castPointCore({-0.5, 0.25, 0}, {1, 0, 0}, tri, 0.25, hit));
}

TEST(capsule_lands_on_a_triangle_face_or_meets_its_edge_first)
{
    // Radius 0.25. Upright (half axis 0.5) from 2 m over: the lower end stops 0.25 over the face after
    // 1.25 m of the 2.
    const Vector3 corners[3] = {{-1, 0, -1}, {1, 0, -1}, {0, 0, 1}};
    Vector3 normals[2];
    coreNormals(corners, TRIANGLE_TOPOLOGY, {}, normals);
    const ConvexCore tri{corners, normals, 3, &TRIANGLE_TOPOLOGY};
    CastHit3D hit;
    CHECK(castSegmentCore({0, 2, 0}, {0, 0.5, 0}, {0, -2, 0}, tri, 0.25, hit));
    CHECK(near(hit.t, 0.625, T) && near(hit.normal, Vector3::UP, N));
    // Tilted (half axis (0.3, 0.4, 0)): the lower end (-0.3, 1.6, 0) is over the face; 1.35 m of 2.
    CHECK(castSegmentCore({0, 2, 0}, {0.3, 0.4, 0}, {0, -2, 0}, tri, 0.25, hit));
    CHECK(near(hit.t, 0.675, T) && near(hit.normal, Vector3::UP, N));

    // A triangle with an edge along x at z = 0. The capsule (half axis (0, 0.4, 0.3), centre z = -0.1)
    // hangs its lower end at z = -0.4, off the triangle, so reaching the face's height doesn't count;
    // its side meets the edge first. The axis crosses z = 0 at y = 2.1333 and the lines' common normal
    // is (0, 0.6, -0.8): 1.28 apart, closing at 0.6 per metre down, so 0.25 after 1.71667 m of 3.
    const Vector3 right[3] = {{0, 0, 0}, {2, 0, 0}, {0, 0, 2}};
    Vector3 rightNormals[2];
    coreNormals(right, TRIANGLE_TOPOLOGY, {}, rightNormals);
    const ConvexCore edge{right, rightNormals, 3, &TRIANGLE_TOPOLOGY};
    CHECK(castSegmentCore({1, 2, -0.1}, {0, 0.4, 0.3}, {0, -3, 0}, edge, 0.25, hit));
    CHECK(near(hit.t, 0.57222, T) && near(hit.normal, Vector3{0, 0.6, -0.8}, N));
}

TEST(capsule_lying_flat_lands_on_a_smaller_box)
{
    // A capsule 4 m long along x (ends overhanging the 1 m box) falls flat on its top face: the axis
    // stops 0.5 over y = 0.5, at t = 0.5.
    const Box box({0, 0, 0}, 0.5);
    CastHit3D hit;
    CHECK(castSegmentCore({0, 2, 0}, {2, 0, 0}, {0, -2, 0}, box.core(), 0.5, hit));
    CHECK(near(hit.t, 0.5, T) && near(hit.normal, Vector3::UP, N));
}

TEST(capsule_side_meets_a_box_edge_parallel_to_it)
{
    // Axis along z, overhanging the box; moving along x 0.3 over its top: the top edge's corner
    // meets the capsule's side as the face edge did for a sphere: t = 0.275.
    const Box box({2, 0, 0}, 0.5);
    CastHit3D hit;
    CHECK(castSegmentCore({0, 0.8, 0}, {0, 0, 2}, {4, 0, 0}, box.core(), 0.5, hit));
    CHECK(near(hit.t, 0.275, T) && near(hit.normal, Vector3{-0.8, 0.6, 0}, N));
}

TEST(capsule_axis_crosses_a_segment)
{
    // A bare segment along x; a capsule along z (radius 0.5) lowered across it: the axes cross, and
    // contact is at height 0.5, t = 0.75. Neither end is anywhere near.
    const Vector3 segment[2] = {{-2, 0, 0}, {2, 0, 0}};
    const ConvexCore rod{segment, nullptr, 2, &SEGMENT_TOPOLOGY};
    CastHit3D hit;
    CHECK(castSegmentCore({0, 2, 0}, {0, 0, 2}, {0, -2, 0}, rod, 0.5, hit));
    CHECK(near(hit.t, 0.75, T) && near(hit.normal, Vector3::UP, N));
    CHECK(!castSegmentCore({0, 2, 0}, {0, 0, 2}, {0, -1.4, 0}, rod, 0.5, hit)); // stops 0.6 over it
}

TEST(long_ray_is_cast_in_pieces)
{
    // 40 m, in ten pieces: a sphere of radius 1 at 30 m is met at 29 m, t = 0.725.
    const Vector3 centre{30, 0, 0};
    CastHit3D hit;
    CHECK(castPointCore({0, 0, 0}, {40, 0, 0}, pointCore(centre), 1, hit, StartInside::Ignore));
    CHECK(near(hit.t, 0.725, T));
    CHECK(near(hit.travel, Vector3{29, 0, 0}, 4)); // to 1 mm, finer than t's 1/4096 of 40 m
}

TEST(boxes_overlap_by_separating_axes)
{
    const Box a({0, 0, 0}, 0.5);
    // Turned 45 degrees about y: its corner reaches x = 1.2 - 0.7071 = 0.4929 (inside a), or 0.5429
    // from 1.25 (clear).
    const Vector3 hx{0.35355, 0, -0.35355}, hz{0.35355, 0, 0.35355}, hy{0, 0.5, 0};
    CHECK(coresOverlap(a.core(), Box({1.2, 0, 0}, hx, hy, hz).core()));
    CHECK(!coresOverlap(a.core(), Box({1.25, 0, 0}, hx, hy, hz).core()));
    CHECK(!coresOverlap(a.core(), Box({1, 0, 0}, 0.5).core())); // touching faces don't overlap
    // Diagonally beside a, overlapping its top edge.
    CHECK(coresOverlap(a.core(), Box({0.9, 0.9, 0}, 0.5).core()));
}

TEST(sphere_meets_a_plane)
{
    CastHit3D hit;
    // Floor y = 0, radius 0.5 from 2 m up moving 4 m down: t = 1.5 / 4.
    CHECK(castPointPlane({0, 2, 0}, {0, -4, 0}, 0.5, {0, 0, 0}, Vector3::UP, hit));
    CHECK(near(hit.t, 0.375, T) && hit.normal == Vector3::UP);
    CHECK(!castPointPlane({0, 0.5, 0}, {1, 0, 0}, 0.5, {0, 0, 0}, Vector3::UP, hit)); // resting, sliding
}

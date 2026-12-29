// Tests for the geometry scripts ask about: geometry2d.h and geometry3d.h.

#include "duality/core/math/geometry/geometry2d.h"
#include "duality/core/math/geometry/geometry3d.h"
#include "tests/check.h"

#include <cstdlib>

TEST(closest_point_to_a_segment)
{
    CHECK((geometry2d::closestPointToSegment({5, 7}, {0, 0}, {10, 0}) == Vector2{5, 0}));
    CHECK((geometry2d::closestPointToSegment({-5, 7}, {0, 0}, {10, 0}) == Vector2{0, 0}));
    CHECK((geometry2d::closestPointToSegment({50, 7}, {0, 0}, {10, 0}) == Vector2{10, 0}));
    CHECK((geometry2d::closestPointToSegment({50, 7}, {3, 3}, {3, 3}) == Vector2{3, 3})); // no length
    // On a long line, still to the nearest step.
    CHECK((geometry2d::closestPointToSegment({5001, 9}, {-10000, 0}, {10000, 0}) == Vector2{5001, 0}));

    CHECK((geometry3d::closestPointToSegment({5, 7, 2}, {0, 0, 0}, {0, 0, 10}) == Vector3{0, 0, 2}));
    CHECK((geometry3d::closestPointToSegment({5, 7, 20}, {0, 0, 0}, {0, 0, 10}) == Vector3{0, 0, 10}));
}

TEST(segments_cross)
{
    Vector2 at{-1, -1};
    CHECK(geometry2d::segmentIntersectsSegment({0, 0}, {10, 10}, {0, 10}, {10, 0}, at) && (at == Vector2{5, 5}));
    CHECK(geometry2d::segmentIntersectsSegment({0, 10}, {10, 0}, {10, 10}, {0, 0}, at) && (at == Vector2{5, 5}));
    CHECK(geometry2d::segmentIntersectsSegment({0, 0}, {10, 0}, {10, -5}, {10, 5}, at) && (at == Vector2{10, 0})); // touches
    at = {-1, -1};
    CHECK(!geometry2d::segmentIntersectsSegment({0, 0}, {10, 0}, {11, -5}, {11, 5}, at));
    CHECK(!geometry2d::segmentIntersectsSegment({0, 0}, {10, 0}, {5, 1}, {5, 5}, at));
    CHECK(!geometry2d::segmentIntersectsSegment({0, 0}, {10, 0}, {0, 0}, {10, 0}, at)); // parallel
    CHECK((at == Vector2{-1, -1}));
    // Far across a large map.
    CHECK(geometry2d::segmentIntersectsSegment({-8000, 0}, {8000, 0}, {123, -8000}, {123, 8000}, at));
    CHECK((at == Vector2{123, 0}));
}

TEST(circles_and_polygons)
{
    CHECK(geometry2d::isPointInCircle({3, 4}, {0, 0}, 5));
    CHECK(!geometry2d::isPointInCircle({3, 4.001}, {0, 0}, 5));
    CHECK(!geometry2d::isPointInCircle({5000, 5000}, {0, 0}, 5)); // too far for lengthSquared()
    CHECK(geometry2d::segmentIntersectsCircle({-10, 5}, {10, 5}, {0, 0}, 5));
    CHECK(!geometry2d::segmentIntersectsCircle({-10, 5}, {-4, 5}, {0, 0}, 5));

    // An L, whose dent is at the upper right; both ways round.
    const Vector2 corners[] = {{0, 0}, {5, 0}, {5, 5}, {10, 5}, {10, 10}, {0, 10}};
    const Vector2 reversed[] = {{0, 10}, {10, 10}, {10, 5}, {5, 5}, {5, 0}, {0, 0}};
    for (const Vector2 *l : {corners, reversed})
    {
        CHECK(geometry2d::isPointInPolygon({2, 2}, {l, 6}) && geometry2d::isPointInPolygon({8, 8}, {l, 6}));
        CHECK(!geometry2d::isPointInPolygon({8, 2}, {l, 6})); // in the dent
        CHECK(!geometry2d::isPointInPolygon({-1, 5}, {l, 6}) && !geometry2d::isPointInPolygon({2, 11}, {l, 6}));
    }
    CHECK(!geometry2d::isPointInPolygon({0, 0}, {}));
}

TEST(lines_in_space)
{
    Vector3 p, q;
    geometry3d::closestPointsBetweenSegments({-5, 0, 0}, {5, 0, 0}, {1, 3, -5}, {1, 3, 5}, p, q);
    CHECK((p == Vector3{1, 0, 0}) && (q == Vector3{1, 3, 0}));
    CHECK(geometry3d::segmentIntersectsSphere({-5, 1, 0}, {5, 1, 0}, {0, 0, 0}, 1));
    CHECK(!geometry3d::segmentIntersectsSphere({-5, 1.01, 0}, {5, 1.01, 0}, {0, 0, 0}, 1));
}

TEST(ray_meets_a_plane)
{
    const Plane ground = Plane::fromNormalAndPoint(Vector3::UP, Vector3::ZERO);
    Vector3 hit{7, 7, 7};
    CHECK(geometry3d::rayIntersectsPlane({1, 5, 2}, Vector3::DOWN, ground, hit) && (hit == Vector3{1, 0, 2}));
    CHECK(geometry3d::rayIntersectsPlane({0, -5, 0}, {1, 1, 0}, ground, hit) && (hit == Vector3{5, 0, 0})); // from below
    CHECK(geometry3d::rayIntersectsPlane({0, 3, 0}, {0.5, -0.25, -1}, ground, hit) && (hit == Vector3{6, 0, -12}));
    hit = {7, 7, 7};
    CHECK(!geometry3d::rayIntersectsPlane({0, 5, 0}, Vector3::UP, ground, hit));      // away from it
    CHECK(!geometry3d::rayIntersectsPlane({0, 5, 0}, Vector3::FORWARD, ground, hit)); // along it
    CHECK(!geometry3d::rayIntersectsPlane({0, 100, 0}, Vector3{1, fx12::fromRaw(-1), 0}, ground, hit)); // 400 km away
    CHECK((hit == Vector3{7, 7, 7}));
}

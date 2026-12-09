// Push-out: how far, and which way, a rounded segment (the points within `radius` of the segment a-b: a
// capsule, or a sphere when a == b) must move to stop overlapping a shape. CharacterBody3D::moveAndSlide
// moves first and then pushes its body out of everything near it, as DS-era games did, instead of casting
// ahead (rounded_core.h). Each test finds the nearest points between the segment and the shape, so it costs
// a few dozen products and at most a few divisions, and one square root only when they overlap.
//
// Moving first, a body can pass through a wall thinner than the step it took; moveAndSlide keeps its steps
// under half its radius. The tests here only see overlaps: deep inside a shape, the push goes out by the
// nearest way, which may be the far side. The push's direction is rounded from the nearest points'
// difference: within 2 mm of the right place once they are 10 cm apart, a few percent off when closer.

#pragma once

#include "duality/core/math/linalg/vector3.h"

// A segment the tests treat as a point: its squared length in fx12 raw at most this (under 1.6 cm long).
inline constexpr int64_t POINT_SEGMENT = 1;

struct PushOut
{
    Vector3 normal; // unit: the way out, from the shape towards the segment
    fx12 depth;     // how far along `normal` the segment must move: radius - distance (> 0: overlapping)
    Vector3 point;  // the nearest point on the shape
};

// Each test: true if the segment is closer to the shape than `radius`, with `out` filled.

// Against a triangle with corners c[3] and the unit normal of its plane (n . x = offset on it), from
// either side.
bool pushOutOfTriangle(Vector3 a, Vector3 b, fx12 radius, const Vector3 c[3], Vector3 normal, fx12 offset,
                       PushOut &out);
// Against the segment from p to q (a point when p == q): a capsule's or a sphere's core.
bool pushOutOfSegment(Vector3 a, Vector3 b, fx12 radius, Vector3 p, Vector3 q, PushOut &out);
// Against a box: its centre, its three unit axes and its half size along each. Approximate for a segment
// passing through the box between its ends (within a few mm, four refinements of the nearest points).
bool pushOutOfBox(Vector3 a, Vector3 b, fx12 radius, Vector3 centre, const Vector3 axis[3], const fx12 half[3],
                  PushOut &out);
// Against everything below the plane through `point` with unit normal `normal`.
bool pushOutOfPlane(Vector3 a, Vector3 b, fx12 radius, Vector3 point, Vector3 normal, PushOut &out);

// The nearest points between the segments a-b and p-q (Ericson, Real-Time Collision Detection, 5.1.9):
// sets onFirst and onSecond. Exposed for the tests.
void nearestBetweenSegments(Vector3 a, Vector3 b, Vector3 p, Vector3 q, Vector3 &onFirst, Vector3 &onSecond);

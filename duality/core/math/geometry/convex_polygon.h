// Convex polygons grown by a radius: the shape of every collision shape but the
// world boundary (13d; casting a point against one: point_cast.h).
//
// The general shape: a convex polygon of 1 to MAX_POLYGON_POINTS points grown by a
// radius. 1 point is a circle, 2 a capsule, 3 or more a polygon (a slope, a rotated
// rectangle). Points go round in the positive sense: the signed area
// sum(x_i * y_(i+1) - x_(i+1) * y_i) is positive, which on the screen (y down) is
// clockwise. Then the outward normal of the edge from p to q is (q - p) turned to
// (dy, -dx), normalized. orientPolygon() puts points in that order.
//
// Moving shape A against shape B is moving A's centre against B grown by A: the
// Minkowski sum of B's points and A's points (relative to A's centre) negated, with
// the radii added. For convex polygons the sum is a convex polygon of at most
// nA + nB points (minkowskiSum).

#pragma once

#include "duality/core/math/linalg/vector2.h"

#include <cstdint>

constexpr int MAX_POLYGON_POINTS = 8;                      // a shape's points
constexpr int MAX_SUM_POINTS = 2 * MAX_POLYGON_POINTS;     // a Minkowski sum's

// Reverses `points` if they go round the other way. False if they don't make a
// convex polygon (or repeat a point); 1 or 2 distinct points are fine.
bool orientPolygon(Vector2 *points, int count);

// The Minkowski sum of two convex polygons in the positive sense (orientPolygon), in
// the same sense; `out` holds MAX_SUM_POINTS. Returns its point count.
int minkowskiSum(const Vector2 *a, int countA, const Vector2 *b, int countB, Vector2 *out);

// Is `p` strictly inside the polygon grown by `radius`? (Touching isn't.)
bool polygonContains(Vector2 p, const Vector2 *points, int count, fx12 radius);

// A face of a polygon grown by a radius: the edge a..b, pushed out by the radius
// along its outward unit normal (a == b: a capsule's end cap, a point).
struct GrownFace
{
    Vector2 normal;
    Vector2 a, b;
};
constexpr int MAX_GROWN_FACES = MAX_SUM_POINTS + 2;

// The grown faces of a polygon (a capsule's 2 points: its two sides and two end
// caps). Returns how many; `out` holds MAX_GROWN_FACES.
int grownFaces(const Vector2 *points, int count, GrownFace *out);

// The signed distance of `p` from a face's edge line along its normal, positive
// outside (raw fx12; the radius not subtracted).
int64_t edgeDistanceRaw(const GrownFace &face, Vector2 p);

// Where `p` falls along a face's edge: -1 before a, 0 beside the edge, 1 past b. An end
// cap (a == b) is always -1: callers then test the circle around a.
int positionAlongEdge(const GrownFace &face, Vector2 p);

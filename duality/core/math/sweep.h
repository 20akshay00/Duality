// Sweeps: where a moving point first touches a rounded box. The one primitive
// behind raycasts and moving collision shapes (nodes/tree/physics_server.h;
// walkthrough: docs/physics.html).
//
// A rounded box is an axis-aligned rectangle (centre, half size) grown by a radius:
// its corners are quarter circles. Radius 0 is a plain rectangle; half size 0 is a
// circle. Moving a shape A against a shape B is the same question as moving A's
// centre (a point) against B grown by A (the Minkowski sum), and for circles and
// axis-aligned rectangles that sum is always a rounded box:
//
//     circle r  vs circle R   ->  half 0,          radius r + R
//     circle r  vs rect H     ->  half H,          radius r
//     rect g    vs rect H     ->  half H + g,      radius 0
//     rect g    vs circle R   ->  half g,          radius R
//
// All in fx12 (positions in pixels); the corner arithmetic runs in 64-bit
// integers at 1/64 pixel, so motions up to 512 px and radii up to 256 px are exact
// enough and can't overflow.

#pragma once

#include "duality/core/math/vector2.h"

struct RoundedBox
{
    Vector2 centre;
    Vector2 half;   // >= 0
    fx12 radius; // >= 0
};

struct SweepHit
{
    fx12 t;      // 0..1: the fraction of the motion before contact
    Vector2 normal; // the box's outward unit normal where it was touched
    fx12 depth;  // starting inside (t = 0): how far inside, along the normal; else 0
};

enum class StartInside : uint8_t
{
    Block,  // starting inside (or on the surface): a hit at t = 0 if moving further in (bodies)
    Ignore, // starting inside: no hit (rays, as Godot's hit_from_inside = false)
};

// A world boundary (Godot's WorldBoundaryShape2D): the line through `point`
// across `normal` (a unit vector); everything on the far side is solid.
struct HalfPlane
{
    Vector2 point;
    Vector2 normal;
};

// How far a shape reaching `extent` towards the line (its radius; for a rectangle
// |n.x| * half.x + |n.y| * half.y; 0 for a point) is from touching it: negative
// once it crosses.
fx12 halfPlaneGap(Vector2 centre, fx12 extent, const HalfPlane &plane);

// Does `from + t * motion` come within `extent` of the line? As sweepPoint.
bool sweepHalfPlane(Vector2 from, Vector2 motion, fx12 extent, const HalfPlane &plane, SweepHit &hit,
                    StartInside start = StartInside::Block);

// Does `from + t * motion`, 0 <= t <= 1, touch the box? Fills `hit` if so.
bool sweepPoint(Vector2 from, Vector2 motion, const RoundedBox &box, SweepHit &hit, StartInside start = StartInside::Block);

// --- Convex polygons (13d) ------------------------------------------------------------------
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

constexpr int MAX_POLYGON_POINTS = 8;                      // a shape's points
constexpr int MAX_SUM_POINTS = 2 * MAX_POLYGON_POINTS;     // a Minkowski sum's

// Reverses `points` if they go round the other way. False if they don't make a
// convex polygon (or repeat a point); 1 or 2 distinct points are fine.
bool orientPolygon(Vector2 *points, int count);

// The Minkowski sum of two convex polygons in the positive sense (orientPolygon), in
// the same sense; `out` holds MAX_SUM_POINTS. Returns its point count.
int minkowskiSum(const Vector2 *a, int countA, const Vector2 *b, int countB, Vector2 *out);

// Does `from + t * motion`, 0 <= t <= 1, touch the polygon grown by `radius`? As
// sweepPoint. On ties between two faces (a corner met exactly), the face that the
// motion runs into less wins: sliding along a floor onto a slope climbs it.
bool sweepPointPolygon(Vector2 from, Vector2 motion, const Vector2 *points, int count, fx12 radius, SweepHit &hit,
                       StartInside start = StartInside::Block);

// Is `p` strictly inside the polygon grown by `radius`? (Touching isn't.)
bool polygonContains(Vector2 p, const Vector2 *points, int count, fx12 radius);

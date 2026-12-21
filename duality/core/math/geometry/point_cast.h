// Point casts: where a point moving along a straight line first touches a shape
// (Godot's word for such queries: a raycast, a shape cast). The one primitive
// behind raycasts and moving collision shapes (nodes/servers/physics_server.h;
// walkthrough: docs/learning/physics.html). Shapes: a rounded box (below), a half-plane (a
// world boundary), a convex polygon grown by a radius (convex_polygon.h).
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

#include "duality/core/math/geometry/convex_polygon.h"
#include "duality/core/math/linalg/vector2.h"

struct RoundedBox
{
    Vector2 centre;
    Vector2 half;   // >= 0
    fx12 radius; // >= 0
};

struct CastHit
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

// Does `from + t * motion` come within `extent` of the line? As castPoint.
bool castPointHalfPlane(Vector2 from, Vector2 motion, fx12 extent, const HalfPlane &plane, CastHit &hit,
                    StartInside start = StartInside::Block);

// Does `from + t * motion`, 0 <= t <= 1, touch the box? Fills `hit` if so.
bool castPoint(Vector2 from, Vector2 motion, const RoundedBox &box, CastHit &hit, StartInside start = StartInside::Block);

// Does `from + t * motion`, 0 <= t <= 1, touch the polygon grown by `radius`? As
// castPoint. On ties between two faces (a corner met exactly), the face that the
// motion runs into less wins: sliding along a floor onto a slope climbs it.
bool castPointPolygon(Vector2 from, Vector2 motion, const Vector2 *points, int count, fx12 radius, CastHit &hit,
                      StartInside start = StartInside::Block);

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

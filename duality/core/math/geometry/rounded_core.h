// Rounded cores: the 3D collision primitive (3D-19; the 3D counterpart of point_cast.h).
//
// Every 3D collision shape is a convex core grown by a radius:
//
//     sphere    a point,       grown by its radius
//     capsule   a segment,     grown by its radius
//     box       8 corners,     radius 0
//     triangle  3 corners,     radius 0 (a mesh's; two-sided)
//
// Moving shape A against shape B is the same question as moving A's core against B's core grown by
// r_A + r_B. Moving shapes are spheres and capsules (3d-plan.md, "Made in 3D-19"), so A's core is a
// point or a segment, and the cast is done feature by feature of B's core:
//
//     faces    the face moved out by the radius: a plane, linear in time
//     edges    a cylinder round the edge: a quadratic
//     corners  a sphere round the corner: a quadratic
//
// A moving segment adds its axis meeting an edge (linear: the distance between two lines), a corner
// meeting its side (a quadratic), and lying flat on a face (only when parallel to it; otherwise an
// end touches first). The earliest of all is the contact. Starting touching or inside, a motion is
// blocked only if it goes further in, so a body can slide along a surface and leave it (as in 2D).
//
// Units: metres in fx12. Limits (asserted): a motion of at most MAX_CAST_MOTION (cut into pieces of
// MAX_CAST_STEP), a total radius of at most MAX_CAST_RADIUS, and a core's corners within
// MAX_CORE_REACH of the cast's start (so a level's large triangles must be split). The quadratics run
// in 64-bit at 1/2048 m.

#pragma once

#include "duality/core/math/geometry/point_cast.h" // StartInside
#include "duality/core/math/linalg/vector3.h"

#include <cstdint>

inline constexpr fx12 MAX_CAST_STEP = 4;    // m: a cast's motion is cut into pieces no longer than this
inline constexpr fx12 MAX_CAST_MOTION = 64; // m: the longest motion (or ray) one cast takes
inline constexpr fx12 MAX_CAST_RADIUS = 4;  // m: both shapes' radii together
inline constexpr fx12 MAX_CORE_REACH = 128; // m: how far a core's corners may be from the cast's start

// The faces and edges of a core, by index into its corners. A face's corners go round it in order
// (either way). `solid`: the core has an inside (a box); a triangle, segment or point has none.
struct CoreTopology
{
    const uint8_t (*edges)[2];
    uint8_t edgeCount;
    const uint8_t *faceCorners; // every face's corners, one face after another
    const uint8_t *faceSizes;   // how many corners each face has
    uint8_t faceCount;
    bool solid;
};

// The ready-made kinds. A triangle has two faces (its two sides).
extern const CoreTopology POINT_TOPOLOGY, SEGMENT_TOPOLOGY, TRIANGLE_TOPOLOGY, BOX_TOPOLOGY;
inline constexpr int MAX_CORE_FACE_CORNERS = 8;

// A convex core in the world: its corners, each face's outward unit normal (in topology order), and
// its topology. A view: the arrays belong to the caller.
struct ConvexCore
{
    const Vector3 *corners;
    const Vector3 *normals; // one per face
    uint8_t cornerCount;
    const CoreTopology *topology;
};

// Box corners in BOX_TOPOLOGY's order from a centre and three half-axes (each a column of the
// transform: x, y, z, already scaled).
void boxCorners(Vector3 centre, Vector3 halfX, Vector3 halfY, Vector3 halfZ, Vector3 corners[8]);

// Each face's outward unit normal, from its corners. `inside` is a point inside the core (a solid's
// centre); for a triangle, pass any point: its front face's normal is (b - a) x (c - a), normalized.
void coreNormals(const Vector3 *corners, const CoreTopology &topology, Vector3 inside, Vector3 *normals);

// The nearest point of the core to `p` and the signed distance to it: negative inside a solid core
// (then the point is on the face nearest the surface). `normal`: the unit direction from the core
// towards p (the outward face normal inside, or when p is on the core).
fx12 coreDistance(const ConvexCore &core, Vector3 p, Vector3 &nearest, Vector3 &normal);

// The same for a segment from a to b: its distance to the core (negative inside a solid one, 0 when
// it passes through), and the direction from the core towards the segment's nearest point.
fx12 coreSegmentDistance(const ConvexCore &core, Vector3 a, Vector3 b, Vector3 &normal);

// Two solid cores with radius 0 (boxes): do they overlap? Touching doesn't count. Separating axes.
bool coresOverlap(const ConvexCore &a, const ConvexCore &b);

struct CastHit3D
{
    fx12 t;         // 0..1: the fraction of the motion before contact
    Vector3 travel; // the motion before contact, rounded towards zero (finer than motion * t on long casts)
    Vector3 normal; // the grown core's outward unit normal where it was touched
    fx12 depth;     // starting inside (t = 0): how far inside, along the normal; else 0
};

// Does the point `from + t * motion`, 0 <= t <= 1, touch the core grown by `radius`?
bool castPointCore(Vector3 from, Vector3 motion, const ConvexCore &core, fx12 radius, CastHit3D &hit,
                   StartInside start = StartInside::Block);

// Does the segment `centre +- halfAxis`, moving by `motion`, touch the core grown by `radius`? (A
// capsule: its segment, and the radii of both shapes together.)
bool castSegmentCore(Vector3 centre, Vector3 halfAxis, Vector3 motion, const ConvexCore &core, fx12 radius,
                     CastHit3D &hit, StartInside start = StartInside::Block);

// A plane (a world boundary): everything beyond `point` against `normal` is solid. Does the point,
// reaching `extent` towards the plane (a sphere's radius), touch it? As castPointCore.
bool castPointPlane(Vector3 from, Vector3 motion, fx12 extent, Vector3 point, Vector3 normal, CastHit3D &hit,
                    StartInside start = StartInside::Block);

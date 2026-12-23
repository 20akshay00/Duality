#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // 64-bit products throughout

#include "duality/core/math/geometry/point_cast.h"

#include "duality/core/assert.h"
#include "duality/core/math/scalar/intrinsics.h"

#include <cstdint>

namespace {

constexpr int FINE = 6; // the corner arithmetic's unit: 1/64 px (fx12 raw >> 6)
constexpr int32_t ONE = fx12::ONE;

// Touching a surface, a motion counts as going into it only beyond this (fx12 raw:
// 1/512 px). A slide along a sloped face is exact only up to the rounding of its
// normal (1/4096 px); without the tolerance that rounding reads as "into the
// surface" and the slide stops dead at t = 0.
constexpr int64_t INTO_TOLERANCE = 8;

// Is a motion `d` (raw) going into a surface of unit normal n, beyond the tolerance?
bool goesInto(Vector2 n, int64_t dx, int64_t dy)
{
    return ((int64_t(n.x.raw()) * dx + int64_t(n.y.raw()) * dy) >> 12) < -INTO_TOLERANCE;
}

int64_t sgn(int64_t v) { return (v > 0) - (v < 0); }
int64_t absv(int64_t v) { return v < 0 ? -v : v; }

// A time as a fraction num / den (den > 0), so slab times compare exactly.
struct ExactTime
{
    int64_t num, den;
    bool before(const ExactTime &o) const { return num * o.den < o.num * den; }
    int32_t fx() const { return hw::div64(num * ONE, int32_t(den)); } // as an fx12 raw (only for 0..1)
};

Vector2 unit(int64_t x, int64_t y) { return Vector2{fx12::fromRaw(int32_t(x)), fx12::fromRaw(int32_t(y))}.normalized(); }

// The ray `m + s * d` (m relative to a circle's centre, fine units) against the
// circle of radius r, from outside: the first s in [0, limit] (fx12) at which it
// touches. A standard quadratic: |m + s d|^2 = r^2.
bool castPointCircle(int64_t mx, int64_t my, int64_t dx, int64_t dy, int64_t r, int32_t limit, int32_t &s)
{
    const int64_t a = dx * dx + dy * dy, b = mx * dx + my * dy, c = mx * mx + my * my - r * r;
    if (a == 0 || b >= 0) // not moving, or moving away from the centre
        return false;
    const int64_t disc = b * b - a * c;
    if (disc < 0)
        return false; // passes beside it
    const int64_t root = int64_t(hw::sqrt64(uint64_t(disc)));
    int64_t num = -b - root; // >= 0 when starting outside (c > 0)
    if (num < 0)
        num = 0;
    // s = num / a, as fx12 (a < 2^32 and num < 2^33 for motions under 512 px:
    // the products stay under 2^45).
    if (num * ONE > int64_t(limit) * a)
        return false; // beyond the motion
    s = int32_t(num * ONE / a);
    return true;
}

} // namespace

bool castPoint(Vector2 from, Vector2 motion, const RoundedBox &box, CastHit &hit, StartInside start)
{
    const int64_t qx = int64_t(from.x.raw()) - box.centre.x.raw(), qy = int64_t(from.y.raw()) - box.centre.y.raw();
    const int64_t dx = motion.x.raw(), dy = motion.y.raw();
    const int64_t hx = box.half.x.raw(), hy = box.half.y.raw(), r = box.radius.raw();
    const int64_t Hx = hx + r, Hy = hy + r; // the box around the whole shape
    DL_ASSERT(absv(dx) <= 512 * ONE && absv(dy) <= 512 * ONE, "point cast: a motion over 512 px in one step");
    DL_ASSERT(r <= 256 * ONE, "point cast: a radius over 256 px");

    // 1. The outer box, by slabs: the times the point is within |x| <= Hx and |y| <= Hy.
    ExactTime enter{-1, 1}, exit{2, 1}; // "always" for a motionless axis inside its slab
    bool enterX = false;
    for (int axis = 0; axis < 2; axis++)
    {
        const int64_t q = axis ? qy : qx, d = axis ? dy : dx, H = axis ? Hy : Hx;
        if (d == 0)
        {
            if (absv(q) >= H)
                return false; // beside the slab (or sliding along its edge), and staying there
            continue;
        }
        // Enters at the face facing the motion, leaves at the far one.
        ExactTime in{(d > 0 ? -H - q : H - q), d}, out{(d > 0 ? H - q : -H - q), d};
        if (d < 0)
            in = {-in.num, -d}, out = {-out.num, -d};
        if (enter.before(in))
        {
            enter = in;
            enterX = axis == 0;
        }
        if (out.before(exit))
            exit = out;
    }
    if (exit.before(enter) || exit.num < 0 || enter.num > enter.den)
        return false; // misses the outer box, or meets it behind or beyond the motion

    // 2a. Starting outside (or on) the outer box: the entry point is on its face,
    //     or in one of its corner squares, where the shape is the quarter circle.
    if (enter.num >= 0)
    {
        const int32_t t = enter.fx();
        const int64_t ex = qx + ((dx * t) >> 12), ey = qy + ((dy * t) >> 12);
        if (r == 0 || absv(ex) <= hx || absv(ey) <= hy)
        {
            hit.t = fx12::fromRaw(t);
            hit.normal = enterX ? Vector2{fx12(int(-sgn(dx))), 0} : Vector2{0, fx12(int(-sgn(dy)))};
            hit.depth = 0;
            return true;
        }
        const int64_t kx = sgn(ex) * hx, ky = sgn(ey) * hy; // the corner's circle
        int32_t s;
        if (!castPointCircle((ex - kx) >> FINE, (ey - ky) >> FINE, dx >> FINE, dy >> FINE, r >> FINE, ONE - t, s))
            return false; // through the corner square, past the quarter circle
        const int32_t total = t + s;
        hit.t = fx12::fromRaw(total);
        hit.normal = unit(qx + ((dx * total) >> 12) - kx, qy + ((dy * total) >> 12) - ky);
        hit.depth = 0;
        return true;
    }

    // 2b. Starting inside the outer box: inside the shape, or in a corner square
    //     outside its quarter circle.
    const int64_t ax = absv(qx), ay = absv(qy);
    Vector2 normal;
    int64_t depth;
    if (ax <= hx || ay <= hy)
    {
        // Inside: push out across the nearer face.
        const bool alongX = ax > hx || (ay <= hy && Hx - ax < Hy - ay);
        const int64_t sx = qx ? sgn(qx) : -sgn(dx), sy = qy ? sgn(qy) : -sgn(dy);
        normal = alongX ? Vector2{fx12(int(sx ? sx : 1)), 0} : Vector2{0, fx12(int(sy ? sy : 1))};
        depth = alongX ? Hx - ax : Hy - ay;
    }
    else
    {
        const int64_t kx = sgn(qx) * hx, ky = sgn(qy) * hy;
        const int64_t vx = qx - kx, vy = qy - ky;
        if ((vx >> FINE) * (vx >> FINE) + (vy >> FINE) * (vy >> FINE) > (r >> FINE) * (r >> FINE))
        {
            int32_t s; // outside the shape: the corner circle from here
            if (!castPointCircle(vx >> FINE, vy >> FINE, dx >> FINE, dy >> FINE, r >> FINE, ONE, s))
                return false;
            hit.t = fx12::fromRaw(s);
            hit.normal = unit(qx + ((dx * s) >> 12) - kx, qy + ((dy * s) >> 12) - ky);
            hit.depth = 0;
            return true;
        }
        normal = unit(vx, vy);
        if (normal == Vector2{})
            normal = unit(sgn(qx), sgn(qy));
        depth = r - (int64_t(hw::sqrt64(uint64_t((vx >> FINE) * (vx >> FINE) + (vy >> FINE) * (vy >> FINE)))) << FINE);
    }
    if (start == StartInside::Ignore)
        return false;
    // Touching or overlapping: blocked only when moving further in. (Moving along
    // the surface or away is free: that is what lets a body slide and leave.)
    if (!goesInto(normal, dx, dy))
        return false;
    hit.t = 0;
    hit.normal = normal;
    hit.depth = fx12::fromRaw(int32_t(depth < 0 ? 0 : depth));
    return true;
}

// --- Half-planes ------------------------------------------------------------------------

fx12 halfPlaneGap(Vector2 centre, fx12 extent, const HalfPlane &plane)
{
    const int64_t s = (int64_t(plane.normal.x.raw()) * (int64_t(centre.x.raw()) - plane.point.x.raw()) +
                       int64_t(plane.normal.y.raw()) * (int64_t(centre.y.raw()) - plane.point.y.raw())) >> 12;
    return fx12::fromRaw(int32_t(s - extent.raw()));
}

bool castPointHalfPlane(Vector2 from, Vector2 motion, fx12 extent, const HalfPlane &plane, CastHit &hit, StartInside start)
{
    // The gap along the normal, and how fast the motion closes it: contact when
    // gap + t * closing = 0.
    const int64_t gap = halfPlaneGap(from, extent, plane).raw();
    const int64_t closing =
        (int64_t(plane.normal.x.raw()) * motion.x.raw() + int64_t(plane.normal.y.raw()) * motion.y.raw()) >> 12;
    if (gap <= 0) // touching or across: as for boxes, blocked only going further in
    {
        if (start == StartInside::Ignore || closing >= 0)
            return false;
        hit.t = 0;
        hit.normal = plane.normal;
        hit.depth = fx12::fromRaw(int32_t(-gap));
        return true;
    }
    if (closing >= 0 || gap > -closing) // moving away, or not reaching it within the motion
        return false;
    hit.t = fx12::fromRaw(int32_t(gap * ONE / -closing));
    hit.normal = plane.normal;
    hit.depth = 0;
    return true;
}

bool castPointPolygon(Vector2 from, Vector2 motion, const Vector2 *points, int count, fx12 radius, CastHit &hit,
                       StartInside start)
{
    if (count == 1)
        return castPoint(from, motion, RoundedBox{points[0], {}, radius}, hit, start);
    DL_ASSERT(count >= 2 && count <= MAX_SUM_POINTS, "point cast: a polygon of %d points", count);
    const int64_t dx = motion.x.raw(), dy = motion.y.raw(), r = radius.raw();
    DL_ASSERT(absv(dx) <= 512 * ONE && absv(dy) <= 512 * ONE, "point cast: a motion over 512 px in one step");
    GrownFace faces[MAX_GROWN_FACES];
    const int nf = grownFaces(points, count, faces);

    // 1. Clip the path to every face's half-plane (Cyrus-Beck): inside face i while
    //    gap_i + t * rate_i <= 0, gap_i being the distance outside the grown face.
    ExactTime enter{-1, 1}, exit{2, 1};
    int enterFace = -1, deepest = 0;
    int64_t enterRate = 0, deepestGap = INT64_MIN;
    bool outside = false;
    for (int f = 0; f < nf; f++)
    {
        const int64_t gap = edgeDistanceRaw(faces[f], from) - r;
        const int64_t rate = (int64_t(faces[f].normal.x.raw()) * dx + int64_t(faces[f].normal.y.raw()) * dy) >> 12;
        if (gap > deepestGap)
            deepestGap = gap, deepest = f;
        if (gap > 0)
            outside = true;
        if (rate == 0)
        {
            if (gap >= 0)
                return false; // beside the face (or sliding along it), staying there
            continue;
        }
        if (rate < 0)
        {
            if (gap <= 0)
                continue; // inside this half-plane already
            const ExactTime in{gap, -rate};
            // The latest entry; on a tie, the face the motion runs into less.
            if (enterFace < 0 || enter.before(in) || (!in.before(enter) && rate > enterRate))
                enter = in, enterFace = f, enterRate = rate;
        }
        else
        {
            if (gap > 0)
                return false; // outside and moving away
            const ExactTime out{-gap, rate};
            if (out.before(exit))
                exit = out;
        }
    }

    if (outside)
    {
        if (enterFace < 0 || exit.before(enter) || enter.num > enter.den)
            return false;
        // 2a. The entry point is on a grown face: on its segment's band it touches the
        //     face; beyond either end, the corner there is a circle (the radius).
        const int32_t t = enter.fx();
        const Vector2 at{fx12::fromRaw(int32_t(from.x.raw() + ((dx * t) >> 12))),
                         fx12::fromRaw(int32_t(from.y.raw() + ((dy * t) >> 12)))};
        const GrownFace &f = faces[enterFace];
        const int side = positionAlongEdge(f, at);
        if (r == 0 || side == 0)
        {
            hit.t = fx12::fromRaw(t);
            hit.normal = f.normal;
            hit.depth = 0;
            return true;
        }
        const Vector2 corner = side < 0 ? f.a : f.b;
        const int64_t ex = int64_t(at.x.raw()) - corner.x.raw(), ey = int64_t(at.y.raw()) - corner.y.raw();
        int32_t s;
        if (!castPointCircle(ex >> FINE, ey >> FINE, dx >> FINE, dy >> FINE, r >> FINE, ONE - t, s))
            return false;
        const int32_t total = t + s;
        hit.t = fx12::fromRaw(total);
        hit.normal = unit(int64_t(from.x.raw()) + ((dx * total) >> 12) - corner.x.raw(),
                          int64_t(from.y.raw()) + ((dy * total) >> 12) - corner.y.raw());
        hit.depth = 0;
        return true;
    }

    // 2b. Starting inside every grown face: inside the shape if within the nearest
    //     face's band, or within the radius of the corner beyond it.
    const GrownFace &f = faces[deepest];
    const int side = positionAlongEdge(f, from);
    Vector2 normal = f.normal;
    int64_t depth = -deepestGap;
    if (side != 0 && r > 0)
    {
        const Vector2 corner = side < 0 ? f.a : f.b;
        const int64_t vx = int64_t(from.x.raw()) - corner.x.raw(), vy = int64_t(from.y.raw()) - corner.y.raw();
        const int64_t d2 = (vx >> FINE) * (vx >> FINE) + (vy >> FINE) * (vy >> FINE);
        if (d2 > (r >> FINE) * (r >> FINE))
        {
            int32_t s; // outside the shape, in the corner: the corner's circle from here
            if (!castPointCircle(vx >> FINE, vy >> FINE, dx >> FINE, dy >> FINE, r >> FINE, ONE, s))
                return false;
            hit.t = fx12::fromRaw(s);
            hit.normal = unit(int64_t(from.x.raw()) + ((dx * s) >> 12) - corner.x.raw(),
                              int64_t(from.y.raw()) + ((dy * s) >> 12) - corner.y.raw());
            hit.depth = 0;
            return true;
        }
        if (vx || vy)
            normal = unit(vx, vy);
        depth = r - (int64_t(hw::sqrt64(uint64_t(d2))) << FINE);
    }
    if (start == StartInside::Ignore)
        return false;
    if (!goesInto(normal, dx, dy))
        return false; // touching or inside: blocked only moving further in
    hit.t = 0;
    hit.normal = normal;
    hit.depth = fx12::fromRaw(int32_t(depth < 0 ? 0 : depth));
    return true;
}

#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // 64-bit products throughout

#include "duality/core/math/geometry/rounded_core.h"

#include "duality/core/assert.h"

#include <algorithm>
#include <cstdint>

// --- Topologies -----------------------------------------------------------------------------

namespace {

constexpr uint8_t SEGMENT_EDGES[][2] = {{0, 1}};
constexpr uint8_t TRIANGLE_EDGES[][2] = {{0, 1}, {1, 2}, {2, 0}};
constexpr uint8_t TRIANGLE_FACES[] = {0, 1, 2, 0, 2, 1};
constexpr uint8_t TRIANGLE_SIZES[] = {3, 3};
// Box corner i is centre +- x +- y +- z, with bit 0 for +x, bit 1 for +y, bit 2 for +z.
constexpr uint8_t BOX_EDGES[][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                                    {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
constexpr uint8_t BOX_FACES[] = {0, 2, 6, 4, 1, 3, 7, 5, 0, 1, 5, 4, 2, 3, 7, 6, 0, 1, 3, 2, 4, 5, 7, 6};
constexpr uint8_t BOX_SIZES[] = {4, 4, 4, 4, 4, 4};

} // namespace

const CoreTopology POINT_TOPOLOGY{nullptr, 0, nullptr, nullptr, 0, false};
const CoreTopology SEGMENT_TOPOLOGY{SEGMENT_EDGES, 1, nullptr, nullptr, 0, false};
const CoreTopology TRIANGLE_TOPOLOGY{TRIANGLE_EDGES, 3, TRIANGLE_FACES, TRIANGLE_SIZES, 2, false};
const CoreTopology BOX_TOPOLOGY{BOX_EDGES, 12, BOX_FACES, BOX_SIZES, 6, true};

namespace {

constexpr int32_t ONE = fx12::ONE;
constexpr int FINE = 1; // the quadratics' unit: 1/2048 m (fx12 raw >> 1)

// Touching a surface, a motion counts as going into it only beyond this (fx12 raw per step: about
// 1 mm). Rounding of normals and of contact positions reads as "slightly into the surface"; without
// the tolerance a slide along a surface would stop dead.
constexpr int64_t INTO_TOLERANCE = 4;
// A segment counts as lying flat on a face when its ends' heights over it differ by at most this
// (fx12 raw: 4 mm).
constexpr int64_t FLAT_TOLERANCE = 16;

int64_t absv(int64_t v) { return v < 0 ? -v : v; }
int64_t maxAbs(Vector3 v) { return std::max({absv(v.x.raw()), absv(v.y.raw()), absv(v.z.raw())}); }

// A vector of raw 64-bit components (products of fx12 raws: scale 2^24).
struct Wide3
{
    int64_t x, y, z;
};

Wide3 wideCross(Vector3 a, Vector3 b)
{
    const int64_t ax = a.x.raw(), ay = a.y.raw(), az = a.z.raw(), bx = b.x.raw(), by = b.y.raw(), bz = b.z.raw();
    return {ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx};
}

int bitLength(uint64_t v)
{
    int n = 0;
    while (v)
        v >>= 1, n++;
    return n;
}

// The direction of a wide vector, shifted down so each component fits in `bits` bits (sign
// included). Zero stays zero.
Vector3 narrowed(Wide3 w, int bits)
{
    const int shift = std::max(0, bitLength(uint64_t(std::max({absv(w.x), absv(w.y), absv(w.z)}))) - (bits - 1));
    return {fx12::fromRaw(int32_t(w.x >> shift)), fx12::fromRaw(int32_t(w.y >> shift)),
            fx12::fromRaw(int32_t(w.z >> shift))};
}

// The unit vector along (x, y, z), any size. Zero stays zero.
Vector3 unitOf(int64_t x, int64_t y, int64_t z)
{
    while (absv(x) >= (int64_t(1) << 30) || absv(y) >= (int64_t(1) << 30) || absv(z) >= (int64_t(1) << 30))
        x >>= 1, y >>= 1, z >>= 1;
    const int64_t len = int64_t(hw::sqrt64(uint64_t(x * x + y * y + z * z)));
    if (len == 0)
        return {};
    return {fx12::fromRaw(hw::div64(x * ONE, int32_t(len))), fx12::fromRaw(hw::div64(y * ONE, int32_t(len))),
            fx12::fromRaw(hw::div64(z * ONE, int32_t(len)))};
}
Vector3 unitOf(Wide3 w) { return unitOf(w.x, w.y, w.z); }
Vector3 unitOf(Vector3 v) { return unitOf(v.x.raw(), v.y.raw(), v.z.raw()); }

// n . v for a unit n, in fx12 raw (rounded down).
int64_t along(Vector3 n, Vector3 v) { return n.rawDot(v) >> 12; }

// num / den as a fraction of 2^20, for 0 <= num <= den (den > 0).
int64_t fraction20(int64_t num, int64_t den)
{
    while (den >= (int64_t(1) << 42))
        num >>= 1, den >>= 1;
    if (den == 0)
        return 0;
    return hw::div64by64(num << 20, den);
}

// a + v * f / 2^20.
Vector3 pointAlong(Vector3 a, Vector3 v, int64_t f20)
{
    return {fx12::fromRaw(int32_t(a.x.raw() + ((int64_t(v.x.raw()) * f20) >> 20))),
            fx12::fromRaw(int32_t(a.y.raw() + ((int64_t(v.y.raw()) * f20) >> 20))),
            fx12::fromRaw(int32_t(a.z.raw() + ((int64_t(v.z.raw()) * f20) >> 20)))};
}

// v * t for an fx12 fraction t, each component rounded towards zero.
Vector3 scaledTowardZero(Vector3 v, int32_t t)
{
    auto s = [&](fx12 c) { return fx12::fromRaw(int32_t(int64_t(c.raw()) * t / ONE)); };
    return {s(v.x), s(v.y), s(v.z)};
}

bool goesInto(Vector3 n, Vector3 motion) { return along(n, motion) < -INTO_TOLERANCE; }

// The part of v across the line along e: v - e (v.e)/(e.e), in raw. Exact up to the division.
Vector3 across(Vector3 v, Vector3 e)
{
    const int64_t ee = e.rawDot(e) >> 12, ve = e.rawDot(v) >> 12; // fx12 raw: under 2^40 for 128 m edges
    if (ee == 0)
        return v;
    auto c = [&](fx12 vi, fx12 ei) {
        return fx12::fromRaw(int32_t(hw::div64by64(int64_t(vi.raw()) * ee - int64_t(ei.raw()) * ve, ee)));
    };
    return {c(v.x, e.x), c(v.y, e.y), c(v.z, e.z)};
}

// The point `m + s d` (m relative to a centre, d its motion, both raw) against the sphere of radius
// r round the centre, from outside: the first s in [0, limit] (fx12 raw) at which it touches.
// Callers reject beforehand any m more than r + |d| from the centre on an axis, so the values stay
// under 8 m: 2^14 at 1/2048 m, their squares' products under 2^60.
bool castPointSphere(Vector3 m, Vector3 d, fx12 r, int32_t limit, int32_t &s)
{
    const int64_t mx = m.x.raw() >> FINE, my = m.y.raw() >> FINE, mz = m.z.raw() >> FINE;
    const int64_t dx = d.x.raw() >> FINE, dy = d.y.raw() >> FINE, dz = d.z.raw() >> FINE;
    const int64_t rr = r.raw() >> FINE;
    const int64_t a = dx * dx + dy * dy + dz * dz, b = mx * dx + my * dy + mz * dz;
    const int64_t c = mx * mx + my * my + mz * mz - rr * rr;
    if (a == 0 || b >= 0 || c <= 0) // not moving, moving away, or starting inside (handled by the caller)
        return false;
    const int64_t disc = b * b - a * c;
    if (disc < 0)
        return false; // passes beside it
    const int64_t num = -b - int64_t(hw::sqrt64(uint64_t(disc)));
    if (num < 0 || num * ONE > int64_t(limit) * a)
        return false;
    s = int32_t(hw::div64by64(num * ONE, a));
    return true;
}

// Could a point at m (relative to a feature) moving by d come within r of it on every axis?
bool mayReach(Vector3 m, Vector3 d, fx12 r)
{
    return abs(m.x) <= r + abs(d.x) && abs(m.y) <= r + abs(d.y) && abs(m.z) <= r + abs(d.z);
}

// The face's corners, by index.
struct FaceCorners
{
    const uint8_t *index;
    int count;
};

FaceCorners faceOf(const CoreTopology &t, int f)
{
    int first = 0;
    for (int i = 0; i < f; i++)
        first += t.faceSizes[i];
    return {t.faceCorners + first, t.faceSizes[f]};
}

// Is q (on or near the face's plane) over the face? Each edge's side test, in either winding.
bool overFace(const ConvexCore &core, FaceCorners face, Vector3 normal, Vector3 q)
{
    bool positive = false, negative = false;
    for (int i = 0; i < face.count; i++)
    {
        const Vector3 a = core.corners[face.index[i]], b = core.corners[face.index[(i + 1) % face.count]];
        const Wide3 c = wideCross(b - a, q - a);
        const int64_t w = c.x * normal.x.raw() + c.y * normal.y.raw() + c.z * normal.z.raw();
        positive |= w > 0;
        negative |= w < 0;
    }
    return !(positive && negative);
}

// The nearest point to p on the segment a..b.
Vector3 nearestOnSegment(Vector3 a, Vector3 b, Vector3 p)
{
    const Vector3 e = b - a;
    const int64_t num = e.rawDot(p - a), den = e.rawDot(e);
    if (num <= 0 || den == 0)
        return a;
    if (num >= den)
        return b;
    return pointAlong(a, e, fraction20(num, den));
}

// The nearest points of two segments p1..q1 and p2..q2 (Ericson, Real-Time Collision Detection
// 5.1.9), with the dot products shifted down together so their products fit in 64 bits.
void nearestOfSegments(Vector3 p1, Vector3 q1, Vector3 p2, Vector3 q2, Vector3 &c1, Vector3 &c2)
{
    const Vector3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    int64_t a = d1.rawDot(d1), e = d2.rawDot(d2), f = d2.rawDot(r), c = d1.rawDot(r), b = d1.rawDot(d2);
    const int shift = std::max(0, bitLength(uint64_t(std::max({a, e, absv(f), absv(c), absv(b)}))) - 30);
    a >>= shift, e >>= shift, f >>= shift, c >>= shift, b >>= shift;
    constexpr int64_t UNIT = int64_t(1) << 20;
    auto clamp01 = [](int64_t num, int64_t den) -> int64_t { // num / den in [0, 1], as a fraction of 2^20
        if (den <= 0 || num <= 0)
            return 0;
        return num >= den ? UNIT : fraction20(num, den);
    };
    int64_t s, t;
    if (a == 0 && e == 0)
        s = t = 0;
    else if (a == 0)
        s = 0, t = clamp01(f, e);
    else if (e == 0)
        t = 0, s = clamp01(-c, a);
    else
    {
        const int64_t denom = a * e - b * b;
        s = denom > 0 ? clamp01(b * f - c * e, denom) : 0;
        const int64_t tnum = ((b * s) >> 20) + f; // t = (b s + f) / e
        if (tnum <= 0)
            t = 0, s = clamp01(-c, a);
        else if (tnum >= e)
            t = UNIT, s = clamp01(b - c, a);
        else
            t = fraction20(tnum, e);
    }
    c1 = pointAlong(p1, d1, s);
    c2 = pointAlong(p2, d2, t);
}

// Do the lines a + u w and c + v e come nearest at 0 <= u <= 1 and 0 <= v <= 1? (Not parallel.)
bool nearestInside(Vector3 a, Vector3 w, Vector3 c, Vector3 e)
{
    const Vector3 r = a - c;
    int64_t A = w.rawDot(w), B = w.rawDot(e), C = e.rawDot(e), D = w.rawDot(r), E = e.rawDot(r);
    const int shift = std::max(0, bitLength(uint64_t(std::max({A, C, absv(B), absv(D), absv(E)}))) - 30);
    A >>= shift, B >>= shift, C >>= shift, D >>= shift, E >>= shift;
    const int64_t denom = A * C - B * B;
    if (denom <= 0)
        return false;
    const int64_t u = B * E - C * D, v = A * E - B * D;
    return u >= 0 && u <= denom && v >= 0 && v <= denom;
}

// The earliest contact found so far. On a tie, the surface the motion runs into less wins: sliding
// along a floor onto a slope climbs it.
struct Earliest
{
    bool found = false;
    int32_t t = 0;
    Vector3 normal;
    int64_t rate = 0;

    void offer(int32_t at, Vector3 n, Vector3 motion)
    {
        const int64_t r = along(n, motion);
        if (r >= -INTO_TOLERANCE)
            return; // grazing: not into the surface
        if (!found || at < t || (at == t && r > rate))
            found = true, t = at, normal = n, rate = r;
    }
};

// A point from `from` moving by `motion` (outside the grown core) against each feature.
void castPointFeatures(Vector3 from, Vector3 motion, const ConvexCore &core, fx12 radius, Earliest &best)
{
    const CoreTopology &topo = *core.topology;
    // Faces moved out by the radius: crossing the plane from outside, over the face.
    for (int f = 0; f < topo.faceCount; f++)
    {
        const FaceCorners face = faceOf(topo, f);
        const Vector3 n = core.normals[f];
        const int64_t gap = along(n, from - core.corners[face.index[0]]) - radius.raw();
        const int64_t rate = along(n, motion);
        if (gap < 0 || rate >= -INTO_TOLERANCE || gap > -rate)
            continue;
        const int32_t t = int32_t(hw::div64by64(gap * ONE, -rate));
        const Vector3 at = from + scaledTowardZero(motion, t) - n * radius;
        if (overFace(core, face, n, at))
            best.offer(t, n, motion);
    }
    // Edges: cylinders, met between the edge's ends.
    for (int k = 0; k < topo.edgeCount; k++)
    {
        const Vector3 c = core.corners[topo.edges[k][0]], e = core.corners[topo.edges[k][1]] - c;
        const Vector3 m = across(from - c, e), d = across(motion, e);
        if (!mayReach(m, d, radius))
            continue;
        int32_t t;
        if (!castPointSphere(m, d, radius, ONE, t))
            continue;
        const int64_t along_ = e.rawDot(from + scaledTowardZero(motion, t) - c);
        if (along_ < 0 || along_ > e.rawDot(e))
            continue; // beyond an end: the corner's sphere there
        best.offer(t, unitOf(m + scaledTowardZero(d, t)), motion);
    }
    // Corners: spheres.
    for (int k = 0; k < core.cornerCount; k++)
    {
        const Vector3 m = from - core.corners[k];
        if (!mayReach(m, motion, radius))
            continue;
        int32_t t;
        if (castPointSphere(m, motion, radius, ONE, t))
            best.offer(t, unitOf(m + scaledTowardZero(motion, t)), motion);
    }
}

// The segment a..b moving by `motion` (outside the grown core): what its ends don't cover.
void castSegmentFeatures(Vector3 a, Vector3 b, Vector3 motion, const ConvexCore &core, fx12 radius, Earliest &best)
{
    // A face first. Every point of the grown core lies within the radius of each face's plane, so if the
    // lower end reaches that height and is over the face then, nothing can be touched sooner: the other
    // tests are skipped. A capsule over a floor is nearly always this case, and the full search costs
    // about 0.25 ms a triangle on the DS (melonDS).
    for (int f = 0; f < core.topology->faceCount; f++)
    {
        const FaceCorners face = faceOf(*core.topology, f);
        const Vector3 n = core.normals[f], c0 = core.corners[face.index[0]];
        const int64_t ha = along(n, a - c0), hb = along(n, b - c0), rate = along(n, motion);
        if (absv(ha - hb) <= FLAT_TOLERANCE)
            continue; // lying flat: the full search's face test clips it
        const int64_t gap = std::min(ha, hb) - radius.raw();
        if (gap < 0 || rate >= -INTO_TOLERANCE || gap > -rate)
            continue;
        const int32_t t = int32_t(hw::div64by64(gap * ONE, -rate));
        if (overFace(core, face, n, (ha < hb ? a : b) + scaledTowardZero(motion, t) - n * radius))
        {
            best.offer(t, n, motion);
            return;
        }
    }
    castPointFeatures(a, motion, core, radius, best);
    castPointFeatures(b, motion, core, radius, best);
    const CoreTopology &topo = *core.topology;
    const Vector3 w = b - a;
    if (w == Vector3{})
        return;

    // The axis against an edge: the lines' distance along their common normal is linear in time.
    const Vector3 axis = unitOf(w);
    for (int k = 0; k < topo.edgeCount; k++)
    {
        const Vector3 c = core.corners[topo.edges[k][0]], d = core.corners[topo.edges[k][1]];
        if (maxAbs(axis.cross(unitOf(d - c))) < 16)
            continue; // (nearly) parallel: the ends and corners meet first
        const Vector3 n = narrowed(wideCross(w, d - c), 20); // the common normal, exact in direction
        const int64_t len = int64_t(n.length().raw());
        const int64_t s0 = n.rawDot(a - c) >> 12, rate = n.rawDot(motion) >> 12;
        const int64_t sign = s0 != 0 ? (s0 > 0 ? 1 : -1) : (rate < 0 ? 1 : -1);
        const int64_t reach = (int64_t(radius.raw()) * len) >> 12;
        const int64_t gap = sign * s0 - reach, closing = -sign * rate;
        if (gap < 0 || closing <= 0 || gap > closing)
            continue;
        const int32_t t = int32_t(hw::div64by64(gap * ONE, closing));
        if (nearestInside(a + scaledTowardZero(motion, t), w, c, d - c)) // else an end or a corner meets first
            best.offer(t, unitOf(n) * int(sign), motion);
    }

    // A corner against the segment's side: the corner, moving the other way, against a cylinder.
    for (int k = 0; k < core.cornerCount; k++)
    {
        const Vector3 m = across(core.corners[k] - a, w), d = across(-motion, w);
        if (!mayReach(m, d, radius))
            continue;
        int32_t t;
        if (!castPointSphere(m, d, radius, ONE, t))
            continue;
        const int64_t at = w.rawDot(core.corners[k] - scaledTowardZero(motion, t) - a);
        if (at < 0 || at > w.rawDot(w))
            continue;
        best.offer(t, -unitOf(m + scaledTowardZero(d, t)), motion);
    }

    // Lying flat on a face: the face reached by the whole segment at once, over part of the face.
    for (int f = 0; f < topo.faceCount; f++)
    {
        const FaceCorners face = faceOf(topo, f);
        const Vector3 n = core.normals[f], c0 = core.corners[face.index[0]];
        const int64_t ha = along(n, a - c0), hb = along(n, b - c0);
        if (absv(ha - hb) > FLAT_TOLERANCE)
            continue;
        const int64_t gap = std::min(ha, hb) - radius.raw(), rate = along(n, motion);
        if (gap < 0 || rate >= -INTO_TOLERANCE || gap > -rate)
            continue;
        const int32_t t = int32_t(hw::div64by64(gap * ONE, -rate));
        const Vector3 shift = scaledTowardZero(motion, t) - n * radius;
        // Clip the segment to the face, edge by edge (the inside is where the face's centre is).
        Vector3 centre{};
        for (int i = 0; i < face.count; i++)
            centre += core.corners[face.index[i]] / face.count;
        int64_t lo = 0, hi = int64_t(1) << 20;
        bool empty = false;
        for (int i = 0; i < face.count && !empty; i++)
        {
            const Vector3 p = core.corners[face.index[i]], q = core.corners[face.index[(i + 1) % face.count]];
            const Vector3 out = narrowed(wideCross(q - p, n), 20);
            const int64_t inside = out.rawDot(centre - p) >= 0 ? -1 : 1; // out points away from the inside
            const int64_t ea = inside * (out.rawDot(a + shift - p) >> 12), eb = inside * (out.rawDot(b + shift - p) >> 12);
            if (ea > 0 && eb > 0)
                empty = true;
            else if (ea > 0)
                lo = std::max(lo, fraction20(ea, ea - eb));
            else if (eb > 0)
                hi = std::min(hi, fraction20(-ea, eb - ea));
        }
        if (!empty && lo <= hi)
            best.offer(t, n, motion);
    }
}

// Splits a long motion into pieces of at most MAX_CAST_STEP and casts them in turn.
template <class CastPiece>
bool castInPieces(Vector3 motion, CastHit3D &hit, CastPiece castPiece)
{
    DL_ASSERT(maxAbs(motion) <= MAX_CAST_MOTION.raw(), "3D cast: a motion over 64 m");
    const int pieces = int((maxAbs(motion) + MAX_CAST_STEP.raw() - 1) / MAX_CAST_STEP.raw());
    if (pieces <= 1)
    {
        if (!castPiece(Vector3{}, motion, hit))
            return false;
        hit.travel = scaledTowardZero(motion, hit.t.raw());
        return true;
    }
    const Vector3 piece = motion / pieces;
    for (int k = 0; k < pieces; k++)
    {
        const Vector3 offset = piece * k;
        const Vector3 step = k + 1 < pieces ? piece : motion - offset;
        if (castPiece(offset, step, hit))
        {
            hit.travel = offset + scaledTowardZero(step, hit.t.raw());
            hit.t = fx12::fromRaw(int32_t((int64_t(k) * ONE + hit.t.raw()) / pieces));
            return true;
        }
    }
    return false;
}

void checkLimits(Vector3 from, const ConvexCore &core, fx12 radius)
{
    DL_ASSERT(radius >= 0 && radius <= MAX_CAST_RADIUS, "3D cast: a radius over 4 m");
    for (int k = 0; k < core.cornerCount; k++)
        DL_ASSERT(maxAbs(core.corners[k] - from) <= MAX_CORE_REACH.raw(), "3D cast: a corner over 128 m away");
}

} // namespace

// --- Building cores ---------------------------------------------------------------------------

void boxCorners(Vector3 centre, Vector3 halfX, Vector3 halfY, Vector3 halfZ, Vector3 corners[8])
{
    for (int i = 0; i < 8; i++)
        corners[i] = centre + (i & 1 ? halfX : -halfX) + (i & 2 ? halfY : -halfY) + (i & 4 ? halfZ : -halfZ);
}

void coreNormals(const Vector3 *corners, const CoreTopology &topology, Vector3 inside, Vector3 *normals)
{
    for (int f = 0; f < topology.faceCount; f++)
    {
        const FaceCorners face = faceOf(topology, f);
        const Vector3 a = corners[face.index[0]], b = corners[face.index[1]], c = corners[face.index[2]];
        Vector3 n = unitOf(wideCross(b - a, c - a));
        if (topology.solid && n.rawDot(a - inside) < 0)
            n = -n;
        normals[f] = n;
    }
}

// --- Distances --------------------------------------------------------------------------------

fx12 coreDistance(const ConvexCore &core, Vector3 p, Vector3 &nearest, Vector3 &normal)
{
    const CoreTopology &topo = *core.topology;
    if (topo.solid)
    {
        int64_t most = INT64_MIN;
        int mostFace = 0;
        for (int f = 0; f < topo.faceCount; f++)
        {
            const int64_t s = along(core.normals[f], p - core.corners[faceOf(topo, f).index[0]]);
            if (s > most)
                most = s, mostFace = f;
        }
        if (most <= 0) // inside: out across the nearest face
        {
            normal = core.normals[mostFace];
            nearest = p - normal * fx12::fromRaw(int32_t(most));
            return fx12::fromRaw(int32_t(most));
        }
    }
    // The normal is worked out once, for the nearest point: a unit vector costs a square root and three
    // divisions.
    fx12 best = -1;
    Vector3 flatNormal;
    auto consider = [&](Vector3 q, Vector3 n) {
        const fx12 d = (p - q).length();
        if (best < 0 || d < best)
        {
            best = d;
            nearest = q;
            flatNormal = n;
        }
    };
    for (int f = 0; f < topo.faceCount; f++)
    {
        const FaceCorners face = faceOf(topo, f);
        const Vector3 n = core.normals[f];
        const int64_t s = along(n, p - core.corners[face.index[0]]);
        const Vector3 q = p - n * fx12::fromRaw(int32_t(s));
        if (s >= 0 && overFace(core, face, n, q))
            consider(q, n);
    }
    for (int k = 0; k < topo.edgeCount; k++)
        consider(nearestOnSegment(core.corners[topo.edges[k][0]], core.corners[topo.edges[k][1]], p),
                 topo.faceCount ? core.normals[0] : Vector3::UP);
    if (topo.edgeCount == 0)
        for (int k = 0; k < core.cornerCount; k++)
            consider(core.corners[k], Vector3::UP);
    if (best >= 0)
        normal = best > 0 ? unitOf(p - nearest) : flatNormal;
    return best;
}

fx12 coreSegmentDistance(const ConvexCore &core, Vector3 a, Vector3 b, Vector3 &normal)
{
    const CoreTopology &topo = *core.topology;
    Vector3 nearest, n;
    fx12 best = coreDistance(core, a, nearest, normal);
    const fx12 db = coreDistance(core, b, nearest, n);
    if (db < best)
        best = db, normal = n;
    if (best <= 0 && topo.solid)
        return best; // an end inside a solid
    Vector3 edgeGap; // the nearest edge's onSegment - onEdge, made a unit vector once, after the loop
    bool edgeNearest = false;
    for (int k = 0; k < topo.edgeCount; k++)
    {
        Vector3 onSegment, onEdge;
        nearestOfSegments(a, b, core.corners[topo.edges[k][0]], core.corners[topo.edges[k][1]], onSegment, onEdge);
        const fx12 d = (onSegment - onEdge).length();
        if (d < best)
        {
            best = d;
            if (d > 0) // at 0 the normal stays the one before (the ends', or an earlier edge's)
                edgeGap = onSegment - onEdge, edgeNearest = true;
        }
    }
    if (edgeNearest)
        normal = unitOf(edgeGap);
    // Passing through a face.
    for (int f = 0; f < topo.faceCount && best > 0; f++)
    {
        const FaceCorners face = faceOf(topo, f);
        const Vector3 fn = core.normals[f], c0 = core.corners[face.index[0]];
        const int64_t ha = along(fn, a - c0), hb = along(fn, b - c0);
        if ((ha > 0) == (hb > 0) || ha == hb)
            continue;
        const Vector3 q = pointAlong(a, b - a, fraction20(absv(ha), absv(ha - hb)));
        if (overFace(core, face, fn, q))
        {
            best = 0;
            normal = ha > 0 ? fn : -fn;
        }
    }
    return best;
}

bool coresOverlap(const ConvexCore &a, const ConvexCore &b)
{
    // Separated along some axis (touching counts as separated): a face normal of either, or the cross
    // product of an edge of each.
    auto separates = [&](Vector3 axis) {
        if (axis == Vector3{})
            return false;
        int64_t aLo = INT64_MAX, aHi = INT64_MIN, bLo = INT64_MAX, bHi = INT64_MIN;
        for (int i = 0; i < a.cornerCount; i++)
        {
            const int64_t s = axis.rawDot(a.corners[i]);
            aLo = std::min(aLo, s), aHi = std::max(aHi, s);
        }
        for (int i = 0; i < b.cornerCount; i++)
        {
            const int64_t s = axis.rawDot(b.corners[i]);
            bLo = std::min(bLo, s), bHi = std::max(bHi, s);
        }
        return aHi <= bLo || bHi <= aLo;
    };
    for (int f = 0; f < a.topology->faceCount; f++)
        if (separates(a.normals[f]))
            return false;
    for (int f = 0; f < b.topology->faceCount; f++)
        if (separates(b.normals[f]))
            return false;
    for (int i = 0; i < a.topology->edgeCount; i++)
        for (int j = 0; j < b.topology->edgeCount; j++)
        {
            const Vector3 ea = a.corners[a.topology->edges[i][1]] - a.corners[a.topology->edges[i][0]];
            const Vector3 eb = b.corners[b.topology->edges[j][1]] - b.corners[b.topology->edges[j][0]];
            if (separates(narrowed(wideCross(ea, eb), 16)))
                return false;
        }
    return true;
}

// --- Casts ------------------------------------------------------------------------------------

bool castPointCore(Vector3 from, Vector3 motion, const ConvexCore &core, fx12 radius, CastHit3D &hit,
                   StartInside start)
{
    checkLimits(from, core, radius);
    return castInPieces(motion, hit, [&](Vector3 offset, Vector3 step, CastHit3D &h) {
        const Vector3 p = from + offset;
        Vector3 nearest, normal;
        const fx12 d = coreDistance(core, p, nearest, normal);
        if (d <= radius) // touching or inside: blocked only going further in
        {
            if (start == StartInside::Ignore || !goesInto(normal, step))
                return false;
            h = {0, {}, normal, radius - d};
            return true;
        }
        Earliest best;
        castPointFeatures(p, step, core, radius, best);
        if (!best.found)
            return false;
        h = {fx12::fromRaw(best.t), {}, best.normal, 0};
        return true;
    });
}

bool castSegmentCore(Vector3 centre, Vector3 halfAxis, Vector3 motion, const ConvexCore &core, fx12 radius,
                     CastHit3D &hit, StartInside start)
{
    checkLimits(centre, core, radius);
    return castInPieces(motion, hit, [&](Vector3 offset, Vector3 step, CastHit3D &h) {
        const Vector3 a = centre + offset - halfAxis, b = centre + offset + halfAxis;
        Vector3 normal;
        const fx12 d = coreSegmentDistance(core, a, b, normal);
        if (d <= radius)
        {
            if (start == StartInside::Ignore || !goesInto(normal, step))
                return false;
            h = {0, {}, normal, radius - d};
            return true;
        }
        Earliest best;
        castSegmentFeatures(a, b, step, core, radius, best);
        if (!best.found)
            return false;
        h = {fx12::fromRaw(best.t), {}, best.normal, 0};
        return true;
    });
}

bool castPointPlane(Vector3 from, Vector3 motion, fx12 extent, Vector3 point, Vector3 normal, CastHit3D &hit,
                    StartInside start)
{
    const int64_t gap = along(normal, from - point) - extent.raw();
    const int64_t closing = along(normal, motion);
    if (gap <= 0) // touching or across: blocked only going further in
    {
        if (start == StartInside::Ignore || closing >= -INTO_TOLERANCE)
            return false;
        hit = {0, {}, normal, fx12::fromRaw(int32_t(-gap))};
        return true;
    }
    if (closing >= -INTO_TOLERANCE || gap > -closing)
        return false;
    const int32_t t = int32_t(hw::div64by64(gap * ONE, -closing));
    hit = {fx12::fromRaw(t), scaledTowardZero(motion, t), normal, 0};
    return true;
}

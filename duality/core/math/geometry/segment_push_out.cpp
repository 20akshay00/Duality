#include "duality/core/math/scalar/intrinsics.h"
DL_ARM_FILE // 64-bit products throughout: twice as slow as Thumb

#include "duality/core/math/geometry/segment_push_out.h"

#include <algorithm>
#include <cstdint>

namespace {

constexpr int32_t ONE = fx12::ONE;

// x . y in fx12 raw units (the value times 4096).
int64_t dotRaw(Vector3 x, Vector3 y) { return x.rawDot(y) >> fx12::FRAC_BITS; }

// num / den clamped to 0..1, as fx12 raw (den > 0).
int32_t fraction(int64_t num, int64_t den)
{
    if (num <= 0)
        return 0;
    if (num >= den)
        return ONE;
    return int32_t(hw::div64by64(num << fx12::FRAC_BITS, den));
}

Vector3 along(Vector3 from, Vector3 d, int32_t s) { return from + d * fx12::fromRaw(s); }

// The push from the nearest points: out of the shape along the line joining them, or along `fallback`
// when they meet (the segment touches the shape's core).
bool fromNearest(Vector3 onSegment, Vector3 onShape, fx12 radius, Vector3 fallback, PushOut &out)
{
    const Vector3 v = onSegment - onShape;
    const int64_t squared = v.rawDot(v), r = radius.raw();
    if (squared >= r * r)
        return false;
    const int32_t distance = int32_t(hw::sqrt64(uint64_t(squared)));
    if (distance == 0)
        out.normal = fallback;
    else
        out.normal = {fx12::fromRaw(hw::div64(int64_t(v.x.raw()) << fx12::FRAC_BITS, distance)),
                      fx12::fromRaw(hw::div64(int64_t(v.y.raw()) << fx12::FRAC_BITS, distance)),
                      fx12::fromRaw(hw::div64(int64_t(v.z.raw()) << fx12::FRAC_BITS, distance))};
    out.depth = radius - fx12::fromRaw(distance);
    out.point = onShape;
    return true;
}

} // namespace

void nearestBetweenSegments(Vector3 a, Vector3 b, Vector3 p, Vector3 q, Vector3 &onFirst, Vector3 &onSecond)
{
    const Vector3 d1 = b - a, d2 = q - p, r = a - p;
    const int64_t A = dotRaw(d1, d1), E = dotRaw(d2, d2), F = dotRaw(d2, r);
    int32_t s = 0, t = 0;
    if (A <= POINT_SEGMENT && E <= POINT_SEGMENT)
        ;
    else if (A <= POINT_SEGMENT)
        t = fraction(F, E);
    else
    {
        const int64_t C = dotRaw(d1, r);
        if (E <= POINT_SEGMENT)
            s = fraction(-C, A);
        else
        {
            // s on the infinite lines, clamped; then t for that s, and s again if t had to be clamped.
            const int64_t B = dotRaw(d1, d2), denominator = A * E - B * B;
            s = denominator > 0 ? fraction(B * F - C * E, denominator) : 0;
            const int64_t tNumerator = ((B * s) >> fx12::FRAC_BITS) + F;
            if (tNumerator <= 0)
                s = fraction(-C, A);
            else if (tNumerator >= E)
                t = ONE, s = fraction(B - C, A);
            else
                t = fraction(tNumerator, E);
        }
    }
    onFirst = along(a, d1, s);
    onSecond = along(p, d2, t);
}

bool pushOutOfTriangle(Vector3 a, Vector3 b, fx12 radius, const Vector3 c[3], Vector3 normal, fx12 offset,
                       PushOut &out)
{
    // Heights of the ends over the plane: both farther than the radius on one side, no overlap. Most
    // triangles near a body end here.
    const int64_t h0 = dotRaw(normal, a) - offset.raw(), h1 = dotRaw(normal, b) - offset.raw();
    const int64_t r = radius.raw();
    if ((h0 >= r && h1 >= r) || (h0 <= -r && h1 <= -r))
        return false;
    // Beside it: the segment's box grown by the radius misses the triangle's. Most triangles near the
    // plane but off to one side end here, before the edge tests (about 2 000 cycles on the DS).
    auto apart = [&](fx12 s0, fx12 s1, fx12 c0, fx12 c1, fx12 c2) {
        return std::min(s0, s1) - radius > std::max({c0, c1, c2}) || std::max(s0, s1) + radius < std::min({c0, c1, c2});
    };
    if (apart(a.x, b.x, c[0].x, c[1].x, c[2].x) || apart(a.y, b.y, c[0].y, c[1].y, c[2].y) ||
        apart(a.z, b.z, c[0].z, c[1].z, c[2].z))
        return false;
    // Whether x, seen along the normal, lies over the triangle: on the inner side of each edge (the
    // normal follows the corners' winding). A point off the plane gives the same answer as its foot.
    auto over = [&](Vector3 x) {
        for (int i = 0; i < 3; i++)
            if ((c[i == 2 ? 0 : i + 1] - c[i]).cross(x - c[i]).rawDot(normal) < 0)
                return false;
        return true;
    };
    const Vector3 side = h0 + h1 >= 0 ? normal : -normal; // the side the segment's middle is on

    if ((h0 < 0 && h1 > 0) || (h0 > 0 && h1 < 0))
    {
        // Through the plane: through the triangle itself, it goes out to the middle's side.
        const Vector3 x = along(a, b - a, fraction(h0 < 0 ? -h0 : h0, (h0 < 0 ? -h0 : h0) + (h1 < 0 ? -h1 : h1)));
        if (over(x))
        {
            out.normal = side;
            out.depth = fx12::fromRaw(int32_t(r - (side == normal ? std::min(h0, h1) : -std::max(h0, h1))));
            out.point = x;
            return true;
        }
    }
    else
    {
        // Not through the plane: the end nearer it is the nearest point of the segment to the plane. Over
        // the triangle, its foot is the nearest point of the triangle too (nothing can be nearer than
        // the plane).
        const bool aNearer = (h0 < 0 ? -h0 : h0) <= (h1 < 0 ? -h1 : h1);
        const Vector3 p = aNearer ? a : b;
        const int64_t h = aNearer ? h0 : h1;
        if (over(p))
        {
            out.normal = h > 0 ? normal : h < 0 ? -normal : side;
            out.depth = fx12::fromRaw(int32_t(r - (h < 0 ? -h : h)));
            out.point = p - normal * fx12::fromRaw(int32_t(h));
            return true;
        }
    }

    // Otherwise the nearest points are an end over the triangle and its foot, or on an edge.
    Vector3 onSegment, onTriangle;
    int64_t best = INT64_MAX;
    auto consider = [&](Vector3 s, Vector3 t) {
        const Vector3 v = s - t;
        const int64_t squared = v.rawDot(v);
        if (squared < best)
            best = squared, onSegment = s, onTriangle = t;
    };
    if (over(a))
        consider(a, a - normal * fx12::fromRaw(int32_t(h0)));
    if (over(b))
        consider(b, b - normal * fx12::fromRaw(int32_t(h1)));
    for (int i = 0; i < 3; i++)
    {
        Vector3 s, t;
        nearestBetweenSegments(a, b, c[i], c[i == 2 ? 0 : i + 1], s, t);
        consider(s, t);
    }
    return fromNearest(onSegment, onTriangle, radius, side, out);
}

bool pushOutOfSegment(Vector3 a, Vector3 b, fx12 radius, Vector3 p, Vector3 q, PushOut &out)
{
    Vector3 s, t;
    nearestBetweenSegments(a, b, p, q, s, t);
    return fromNearest(s, t, radius, Vector3::UP, out);
}

bool pushOutOfBox(Vector3 a, Vector3 b, fx12 radius, Vector3 centre, const Vector3 axis[3], const fx12 half[3],
                  PushOut &out)
{
    // In the box's own frame it spans -half..half on each axis.
    auto local = [&](Vector3 v) {
        const Vector3 d = v - centre;
        return Vector3{d.dot(axis[0]), d.dot(axis[1]), d.dot(axis[2])};
    };
    auto world = [&](Vector3 v) { return centre + axis[0] * v.x + axis[1] * v.y + axis[2] * v.z; };
    auto clampToBox = [&](Vector3 v) {
        return Vector3{std::clamp(v.x, -half[0], half[0]), std::clamp(v.y, -half[1], half[1]),
                       std::clamp(v.z, -half[2], half[2])};
    };
    const Vector3 la = local(a), d = local(b) - la;
    const int64_t length = dotRaw(d, d);
    auto onSegment = [&](Vector3 x) { return length <= POINT_SEGMENT ? la : along(la, d, fraction(dotRaw(x - la, d), length)); };

    // The nearest points by turns: the box's point nearest the segment's, then the segment's nearest
    // that. Each turn brings them closer; four are within millimetres for a body's sizes.
    Vector3 s = onSegment({});
    for (int turn = 0; turn < 4; turn++)
    {
        const Vector3 next = onSegment(clampToBox(s));
        if (next == s)
            break;
        s = next;
    }
    const Vector3 q = clampToBox(s);
    if (q != s)
    {
        if (!fromNearest(s, q, radius, Vector3::UP, out))
            return false;
        out.normal = axis[0] * out.normal.x + axis[1] * out.normal.y + axis[2] * out.normal.z;
        out.point = world(out.point);
        return true;
    }
    // Inside: out through the nearest face.
    const fx12 coord[3] = {s.x, s.y, s.z};
    int nearest = 0;
    for (int i = 1; i < 3; i++)
        if (half[i] - abs(coord[i]) < half[nearest] - abs(coord[nearest]))
            nearest = i;
    const bool positive = coord[nearest] >= 0;
    out.normal = positive ? axis[nearest] : -axis[nearest];
    out.depth = radius + half[nearest] - abs(coord[nearest]);
    out.point = world(s) + out.normal * (half[nearest] - abs(coord[nearest]));
    return true;
}

bool pushOutOfPlane(Vector3 a, Vector3 b, fx12 radius, Vector3 point, Vector3 normal, PushOut &out)
{
    const fx12 ha = (a - point).dot(normal), hb = (b - point).dot(normal);
    const fx12 low = std::min(ha, hb);
    if (low >= radius)
        return false;
    out.normal = normal;
    out.depth = radius - low;
    out.point = (ha <= hb ? a : b) - normal * low;
    return true;
}

#include "duality/core/math/geometry/geometry2d.h"

#include "duality/core/math/geometry/segment_fraction.h"

#include <cstdint>

namespace {

// The products in 64 bits, unrounded (scale 2^24).
int64_t rawDot(Vector2 a, Vector2 b)
{
    return int64_t(a.x.raw()) * b.x.raw() + int64_t(a.y.raw()) * b.y.raw();
}
int64_t rawCross(Vector2 a, Vector2 b)
{
    return int64_t(a.x.raw()) * b.y.raw() - int64_t(a.y.raw()) * b.x.raw();
}

Vector2 along(Vector2 a, Vector2 d, int32_t t)
{
    return {segment_fraction::along(a.x, d.x, t), segment_fraction::along(a.y, d.y, t)};
}

} // namespace

namespace geometry2d {

Vector2 closestPointToSegment(Vector2 point, Vector2 a, Vector2 b)
{
    const Vector2 d = b - a;
    const int64_t lengthSquared = rawDot(d, d);
    return lengthSquared == 0 ? a : along(a, d, segment_fraction::of(rawDot(point - a, d), lengthSquared));
}

bool segmentIntersectsSegment(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Vector2 &crossing)
{
    // a + t (b - a) == c + u (d - c), solved by crossing both sides with each direction.
    const Vector2 ab = b - a, cd = d - c, ac = c - a;
    int64_t den = rawCross(ab, cd), t = rawCross(ac, cd), u = rawCross(ac, ab);
    if (den == 0)
        return false;
    if (den < 0)
        den = -den, t = -t, u = -u;
    if (t < 0 || t > den || u < 0 || u > den)
        return false;
    crossing = along(a, ab, segment_fraction::of(t, den));
    return true;
}

bool segmentIntersectsCircle(Vector2 a, Vector2 b, Vector2 centre, fx12 radius)
{
    return isPointInCircle(closestPointToSegment(centre, a, b), centre, radius);
}

bool isPointInCircle(Vector2 point, Vector2 centre, fx12 radius)
{
    const Vector2 d = point - centre;
    return radius >= 0 && rawDot(d, d) <= int64_t(radius.raw()) * radius.raw();
}

bool isPointInPolygon(Vector2 point, PointList corners)
{
    // A line from the point to the right crosses the edges an odd number of times from inside.
    bool inside = false;
    for (int i = 0, before = corners.count - 1; i < corners.count; before = i++)
    {
        const Vector2 p = corners.points[before], q = corners.points[i];
        if ((p.y > point.y) == (q.y > point.y))
            continue;
        const int64_t side = rawCross(q - p, point - p);
        if (q.y > p.y ? side > 0 : side < 0) // the edge passes to the right of the point
            inside = !inside;
    }
    return inside;
}

} // namespace geometry2d

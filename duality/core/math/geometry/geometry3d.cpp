#include "duality/core/math/geometry/geometry3d.h"

#include "duality/core/math/geometry/segment_fraction.h"
#include "duality/core/math/geometry/segment_push_out.h"

#include <cstdint>

namespace geometry3d {

Vector3 closestPointToSegment(Vector3 point, Vector3 a, Vector3 b)
{
    const Vector3 d = b - a;
    const int64_t lengthSquared = d.rawDot(d);
    if (lengthSquared == 0)
        return a;
    const int32_t t = segment_fraction::of((point - a).rawDot(d), lengthSquared);
    return {segment_fraction::along(a.x, d.x, t), segment_fraction::along(a.y, d.y, t),
            segment_fraction::along(a.z, d.z, t)};
}

void closestPointsBetweenSegments(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 &onFirst, Vector3 &onSecond)
{
    nearestBetweenSegments(a, b, c, d, onFirst, onSecond);
    // Its fractions have 12 bits (2 mm off on a segment of 10 m): each point again, from the other one.
    onSecond = closestPointToSegment(onFirst, c, d);
    onFirst = closestPointToSegment(onSecond, a, b);
}

bool segmentIntersectsSphere(Vector3 a, Vector3 b, Vector3 centre, fx12 radius)
{
    const Vector3 d = closestPointToSegment(centre, a, b) - centre;
    return radius >= 0 && d.rawDot(d) <= int64_t(radius.raw()) * radius.raw();
}

bool rayIntersectsPlane(Vector3 origin, Vector3 direction, const Plane &plane, Vector3 &hit)
{
    constexpr int64_t FARTHEST = int64_t(100000) * fx12::ONE;
    int64_t height = plane.distanceTo(origin).raw();      // over the plane, scale 2^12
    int64_t closing = -plane.normal.rawDot(direction);    // towards it, for each length of direction, 2^24
    if (closing < 0)
        height = -height, closing = -closing;
    if (closing == 0 || height < 0)
        return false;
    const int64_t steps[3] = {direction.x.raw(), direction.y.raw(), direction.z.raw()};
    fx12 moved[3];
    for (int i = 0; i < 3; i++)
    {
        // height * step / closing in whole metres, then the rest in fx12 steps: shifted up before one
        // division, the product wouldn't fit in 64 bits.
        const int64_t product = height * steps[i];
        const int64_t whole = hw::div64by64(product, closing);
        if (whole > FARTHEST / fx12::ONE || whole < -FARTHEST / fx12::ONE)
            return false;
        const int64_t rest = product - whole * closing; // smaller than closing
        moved[i] = fx12::fromRaw(int32_t(whole * fx12::ONE + hw::div64by64(rest * fx12::ONE, closing)));
    }
    hit = origin + Vector3{moved[0], moved[1], moved[2]};
    return true;
}

} // namespace geometry3d

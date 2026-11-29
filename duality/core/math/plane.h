// An infinite plane: the points p with normal . p == d (Godot's Plane). `normal` is unit length, `d`
// the plane's signed distance from the origin along it. The side the normal points to is "over".

#pragma once

#include "duality/core/math/fixed.h"
#include "duality/core/math/vector3.h"

struct Plane
{
    Vector3 normal{0, 1, 0};
    fx12 d = 0;

    static constexpr Plane fromNormalAndPoint(Vector3 unitNormal, Vector3 point)
    {
        return {unitNormal, unitNormal.dot(point)};
    }

    // Through three points; the normal is (a - c) x (a - b), normalized (Godot's rule: it points
    // towards a viewer who sees a, b, c clockwise).
    static constexpr Plane fromPoints(Vector3 a, Vector3 b, Vector3 c)
    {
        const Vector3 n = (a - c).cross(a - b).normalized();
        return {n, n.dot(a)};
    }

    constexpr bool operator==(const Plane &) const = default;

    // Signed distance: positive over the plane, negative under it.
    constexpr fx12 distanceTo(Vector3 p) const { return normal.dot(p) - d; }
    constexpr bool isPointOver(Vector3 p) const { return distanceTo(p) > 0; }

    // The nearest point on the plane.
    constexpr Vector3 project(Vector3 p) const { return p - normal * distanceTo(p); }

    // Scaled so the normal is unit length (for planes built from raw coefficients).
    constexpr Plane normalized() const
    {
        const fx12 len = normal.length();
        return len == 0 ? Plane{{}, 0} : Plane{normal / len, d / len};
    }
};

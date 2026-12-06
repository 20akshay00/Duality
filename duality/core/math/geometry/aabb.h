// An axis-aligned bounding box (Godot's AABB): the corner with the smallest coordinates and a
// non-negative size. Bounds of meshes for culling; boxes for the hardware's box test (3D-17).

#pragma once

#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/fixed.h"

#include <algorithm>

struct AABB
{
    Vector3 position; // the minimum corner
    Vector3 size;     // >= 0 on every axis

    constexpr bool operator==(const AABB &) const = default;

    constexpr Vector3 end() const { return position + size; } // the maximum corner
    constexpr Vector3 getCenter() const { return position + size / 2; }

    // Inside or on the surface.
    constexpr bool hasPoint(Vector3 p) const
    {
        const Vector3 e = end();
        return p.x >= position.x && p.x <= e.x && p.y >= position.y && p.y <= e.y && p.z >= position.z &&
               p.z <= e.z;
    }

    // Overlapping volumes (boxes that only touch do not intersect, Godot's rule).
    constexpr bool intersects(const AABB &o) const
    {
        const Vector3 e = end(), oe = o.end();
        return position.x < oe.x && o.position.x < e.x && position.y < oe.y && o.position.y < e.y &&
               position.z < oe.z && o.position.z < e.z;
    }

    // The smallest box holding both.
    constexpr AABB merge(const AABB &o) const
    {
        const Vector3 e = end(), oe = o.end();
        const Vector3 lo{std::min(position.x, o.position.x), std::min(position.y, o.position.y),
                         std::min(position.z, o.position.z)};
        const Vector3 hi{std::max(e.x, oe.x), std::max(e.y, oe.y), std::max(e.z, oe.z)};
        return {lo, hi - lo};
    }

    // Grown to hold the point.
    constexpr AABB expand(Vector3 p) const { return merge({p, {}}); }

    // Grown by `by` on every side.
    constexpr AABB grow(fx12 by) const { return {position - Vector3{by, by, by}, size + Vector3{by, by, by} * 2}; }
};

// The box holding the transformed box (Arvo's method: per axis, add each column's smaller and
// larger contribution).
constexpr AABB operator*(const Transform3D &t, const AABB &box)
{
    const Vector3 lo = box.position, hi = box.end();
    Vector3 newLo = t.origin, newHi = t.origin;
    const Vector3 columns[3] = {t.basis.x, t.basis.y, t.basis.z};
    const fx12 lows[3] = {lo.x, lo.y, lo.z}, highs[3] = {hi.x, hi.y, hi.z};
    for (int j = 0; j < 3; j++)
    {
        const Vector3 a = columns[j] * lows[j], b = columns[j] * highs[j];
        newLo += Vector3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
        newHi += Vector3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
    }
    return {newLo, newHi - newLo};
}

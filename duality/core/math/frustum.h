// The volume a camera sees, as six planes with normals pointing OUT (Projection::getProjectionPlanes).
// A truncated pyramid for a perspective camera, a box for an orthogonal one. Used to skip whole
// meshes before any of their vertices reach the geometry engine (culling).

#pragma once

#include "duality/core/math/aabb.h"
#include "duality/core/math/plane.h"
#include "duality/core/math/vector3.h"

struct Frustum
{
    // (Not NEAR / FAR: windows.h defines those, and near / far, as macros.)
    enum Side
    {
        NEAR_SIDE,
        FAR_SIDE,
        LEFT_SIDE,
        TOP_SIDE,
        RIGHT_SIDE,
        BOTTOM_SIDE,
        SIDE_COUNT
    };

    Plane planes[SIDE_COUNT]; // Godot's order

    constexpr bool isPointInside(Vector3 p) const
    {
        for (const Plane &plane : planes)
            if (plane.isPointOver(p))
                return false;
        return true;
    }

    // True only when the box is certainly out of view: entirely over one of the planes. A box near
    // a corner of the frustum may be out of view and still return false (it is then drawn and
    // clipped by the hardware: correct, only slower).
    constexpr bool isBoxOutside(const AABB &box) const
    {
        const Vector3 e = box.end();
        for (const Plane &plane : planes)
        {
            // The corner furthest under the plane: if even it is over, the whole box is.
            const Vector3 nearest{plane.normal.x > 0 ? box.position.x : e.x,
                                  plane.normal.y > 0 ? box.position.y : e.y,
                                  plane.normal.z > 0 ? box.position.z : e.z};
            if (plane.isPointOver(nearest))
                return true;
        }
        return false;
    }
};

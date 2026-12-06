// The volume a camera sees, as six planes with normals pointing OUT (Frustum::fromCamera).
// A truncated pyramid for a perspective camera, a box for an orthogonal one. Used to skip whole
// meshes before any of their vertices reach the geometry engine (culling).

#pragma once

#include "duality/core/math/geometry/aabb.h"
#include "duality/core/math/geometry/plane.h"
#include "duality/core/math/linalg/projection.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/linalg/vector4.h"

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

    // The six planes of what a camera with `projection` sees, in the space `cameraTransform` maps
    // into (pass the camera's global transform for world-space planes). Godot's
    // Projection::get_projection_planes. Method (Gribb and Hartmann): a point is inside the left
    // plane when x >= -w, i.e. (row 3 + row 0) . (p, 1) >= 0; likewise for each side.
    static constexpr Frustum fromCamera(const Projection &projection, const Transform3D &cameraTransform)
    {
        const Vector4 r0 = projection.row(0), r1 = projection.row(1), r2 = projection.row(2),
                      r3 = projection.row(3);
        Frustum f;
        f.planes[NEAR_SIDE] = cameraTransform * planeOutside(r3 + r2);
        f.planes[FAR_SIDE] = cameraTransform * planeOutside(r3 - r2);
        f.planes[LEFT_SIDE] = cameraTransform * planeOutside(r3 + r0);
        f.planes[TOP_SIDE] = cameraTransform * planeOutside(r3 - r1);
        f.planes[RIGHT_SIDE] = cameraTransform * planeOutside(r3 - r0);
        f.planes[BOTTOM_SIDE] = cameraTransform * planeOutside(r3 + r1);
        return f;
    }

private:
    // Coefficients (a, b, c, e) with a x + b y + c z + e >= 0 inside, as a plane whose normal points
    // out: normal = -(a, b, c), d = e (so normal . p > d exactly when outside), normalized.
    static constexpr Plane planeOutside(Vector4 inside) { return Plane{-inside.xyz(), inside.w}.normalized(); }
};

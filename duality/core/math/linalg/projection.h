// A 4x4 matrix of fx12 (Godot's Projection), stored as four columns: the camera's projection, which
// maps a point in the camera's space (the camera at the origin looking down -z) to clip space
// (x, y, z, w). The geometry engine keeps what lies within -w..w on all three axes and divides by w:
// x and y then run -1..1 across the screen, z -1..1 from the near plane to the far one (OpenGL's
// convention, which the DS shares).
//
// Precision: z/w in fx12 crowds the far half of the depth range into few steps, as on the hardware
// (libnds builds the same matrices in 20.12). Keep near as large and far as small as the scene allows.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/linalg/gx_matrix.h"
#include "duality/core/math/linalg/transform3d.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/linalg/vector4.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/trig.h"

#include <cstdint>

struct Projection
{
    Vector4 x{1, 0, 0, 0}, y{0, 1, 0, 0}, z{0, 0, 1, 0}, w{0, 0, 0, 1}; // the identity

    // --- Construction (Godot's create_*) ---------------------------------------
    // (zNear / zFar, not near / far: windows.h defines those as macros.)

    // A perspective camera: fovY is the full vertical angle in binary radians (70 degrees = 6372),
    // aspect = width / height (4/3 on the DS), zNear and zFar the distances (positive) between which
    // things are drawn.
    static constexpr Projection createPerspective(int fovY, fx12 aspect, fx12 zNear, fx12 zFar)
    {
        DL_ASSERT(zNear > 0 && zFar > zNear, "Projection::createPerspective: need 0 < zNear < zFar");
        const fx12 cotangent = cosFx(fovY / 2) / sinFx(fovY / 2);
        const fx12 depth = zFar - zNear;
        Projection p;
        p.x = {cotangent / aspect, 0, 0, 0};
        p.y = {0, cotangent, 0, 0};
        p.z = {0, 0, -(zFar + zNear) / depth, -1};
        p.w = {0, 0, -(zNear * zFar * 2) / depth, 0};
        return p;
    }

    // An orthogonal camera: the box left..right, bottom..top (camera space), zNear..zFar in front.
    static constexpr Projection createOrthogonal(fx12 left, fx12 right, fx12 bottom, fx12 top, fx12 zNear,
                                                 fx12 zFar)
    {
        DL_ASSERT(right != left && top != bottom && zFar != zNear, "Projection::createOrthogonal: an empty box");
        Projection p;
        p.x = {fx12(2) / (right - left), 0, 0, 0};
        p.y = {0, fx12(2) / (top - bottom), 0, 0};
        p.z = {0, 0, fx12(-2) / (zFar - zNear), 0};
        p.w = {-(right + left) / (right - left), -(top + bottom) / (top - bottom), -(zFar + zNear) / (zFar - zNear), 1};
        return p;
    }

    // An orthogonal camera `size` units tall, centred, aspect = width / height.
    static constexpr Projection createOrthogonalAspect(fx12 size, fx12 aspect, fx12 zNear, fx12 zFar)
    {
        const fx12 halfHeight = size / 2, halfWidth = size * aspect / 2;
        return createOrthogonal(-halfWidth, halfWidth, -halfHeight, halfHeight, zNear, zFar);
    }

    // The transform as a 4x4 matrix (bottom row 0 0 0 1).
    static constexpr Projection fromTransform3D(const Transform3D &t)
    {
        return {{t.basis.x.x, t.basis.x.y, t.basis.x.z, 0},
                {t.basis.y.x, t.basis.y.y, t.basis.y.z, 0},
                {t.basis.z.x, t.basis.z.y, t.basis.z.z, 0},
                {t.origin.x, t.origin.y, t.origin.z, 1}};
    }

    // The same view with every point pushed to the back of the depth range (a sky's projection, Sky3D):
    // clip z becomes w x 4095/4096, so z/w is just in front of the far plane however far the point is,
    // and the near plane moves to the camera itself. x, y and w are kept, so the picture is the same.
    // `wScale` multiplies all four (the picture still unchanged): with a w-buffer the depth is w itself,
    // and w x zFar puts a point 1 metre or more away behind everything else.
    constexpr Projection atTheBack(fx12 wScale = 1) const
    {
        constexpr fx12 back = fx12::fromRaw(4095);
        auto pushed = [&](Vector4 c) { return Vector4{c.x * wScale, c.y * wScale, c.w * back * wScale, c.w * wScale}; };
        return {pushed(x), pushed(y), pushed(z), pushed(w)};
    }

    constexpr bool operator==(const Projection &) const = default;

    // --- Products ---------------------------------------------------------------

    // Row i: component i of each column.
    constexpr Vector4 row(int i) const
    {
        switch (i)
        {
        case 0: return {x.x, y.x, z.x, w.x};
        case 1: return {x.y, y.y, z.y, w.y};
        case 2: return {x.z, y.z, z.z, w.z};
        default: return {x.w, y.w, z.w, w.w};
        }
    }

    constexpr Vector4 operator*(Vector4 v) const
    {
        return {shifted(row(0).rawDot(v)), shifted(row(1).rawDot(v)), shifted(row(2).rawDot(v)), shifted(row(3).rawDot(v))};
    }

    // (A B) v = A (B v). projection * Projection::fromTransform3D(view) is the clip matrix.
    constexpr Projection operator*(const Projection &b) const { return {*this * b.x, *this * b.y, *this * b.z, *this * b.w}; }

    // A point through the projection and the divide by w: x, y, z in -1..1 when in view (Godot's
    // xform of a Vector3). Panics on w = 0 (a point in the camera's own plane).
    constexpr Vector3 projectPoint(Vector3 p) const
    {
        const Vector4 clip = *this * Vector4{p.x, p.y, p.z, 1};
        DL_ASSERT(clip.w != 0, "Projection::projectPoint: the point lies in the camera's plane (w = 0)");
        return {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
    }

    // The way back from the screen: the point in the camera's space that projects to (ndcX, ndcY) (each -1..1
    // across the screen, y up) and lies `depth` in front of the camera (z = -depth). Perspective points
    // spread with depth, orthogonal ones don't. For the projections built above (no z in x' or y').
    constexpr Vector3 pointAtDepth(fx12 ndcX, fx12 ndcY, fx12 depth) const
    {
        const fx12 clipW = z.w * -depth + w.w; // depth (perspective) or 1 (orthogonal)
        return {(ndcX * clipW - w.x) / x.x, (ndcY * clipW - w.y) / y.y, -depth};
    }

    // The view volume as six planes: Frustum::fromCamera (geometry/frustum.h).

    // --- To the hardware ------------------------------------------------------------

    // The 16 words of MTX_LOAD_4x4 (gx_matrix.h): the columns x, y, z, w in order.
    constexpr GxMatrix4x4 toGx() const
    {
        return {{x.x.raw(), x.y.raw(), x.z.raw(), x.w.raw(), y.x.raw(), y.y.raw(), y.z.raw(), y.w.raw(),
                 z.x.raw(), z.y.raw(), z.z.raw(), z.w.raw(), w.x.raw(), w.y.raw(), w.z.raw(), w.w.raw()}};
    }

private:
    static constexpr fx12 shifted(int64_t raw24) { return fx12::fromProductSum(raw24); }
};

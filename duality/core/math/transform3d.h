// A 3D affine transform (Godot's Transform3D): p -> basis p + origin.
//
// A node's local transform maps its own coordinates into its parent's; composition is
// global(child) = global(parent) * local(child), as in 2D. Gameplay keeps transforms on the CPU in
// this form; drawing sends them to the geometry engine with toGx().

#pragma once

#include "duality/core/math/aabb.h"
#include "duality/core/math/basis.h"
#include "duality/core/math/euler_angles.h"
#include "duality/core/math/gx_matrix.h"
#include "duality/core/math/plane.h"
#include "duality/core/math/quaternion.h"
#include "duality/core/math/vector3.h"

#include <algorithm>

struct Transform3D
{
    Basis basis;
    Vector3 origin;

    // A Node3D's local transform: scaled along its own axes, then rotated (YXZ), then moved.
    static constexpr Transform3D fromPositionEulerScale(Vector3 position, EulerAngles rotation, Vector3 scale)
    {
        return {Basis::fromEuler(rotation).scaledLocal(scale), position};
    }

    // At `eye`, facing `target` (a point), up as close to `up` as it can be: a camera's transform.
    static constexpr Transform3D lookingAtFrom(Vector3 eye, Vector3 target, Vector3 up = Vector3::UP)
    {
        return {Basis::lookingAt(target - eye, up), eye};
    }

    constexpr bool operator==(const Transform3D &) const = default;

    // --- Applying it --------------------------------------------------------

    // A point (moved, turned, scaled).
    constexpr Vector3 operator*(Vector3 p) const { return basis * p + origin; }

    // A direction (turned and scaled, not moved).
    constexpr Vector3 applyBasis(Vector3 v) const { return basis * v; }

    // (P * L)(p) = P(L(p)).
    constexpr Transform3D operator*(const Transform3D &l) const { return {basis * l.basis, *this * l.origin}; }

    // A plane carried along: a point on it is transformed, the normal by the inverse transpose
    // (which keeps it perpendicular when the scale is uneven).
    constexpr Plane operator*(const Plane &plane) const
    {
        const Vector3 point = *this * (plane.normal * plane.d);
        const Vector3 n = (basis.inverse().transposed() * plane.normal).normalized();
        return {n, n.dot(point)};
    }

    // The box holding the transformed box (Arvo's method: per axis, add each column's smaller and
    // larger contribution).
    constexpr AABB operator*(const AABB &box) const
    {
        const Vector3 lo = box.position, hi = box.end();
        Vector3 newLo = origin, newHi = origin;
        const Vector3 columns[3] = {basis.x, basis.y, basis.z};
        const fx12 lows[3] = {lo.x, lo.y, lo.z}, highs[3] = {hi.x, hi.y, hi.z};
        for (int j = 0; j < 3; j++)
        {
            const Vector3 a = columns[j] * lows[j], b = columns[j] * highs[j];
            newLo += Vector3{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
            newHi += Vector3{std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
        }
        return {newLo, newHi - newLo};
    }

    // --- Inverses -------------------------------------------------------------

    // For any invertible transform.
    constexpr Transform3D affineInverse() const
    {
        const Basis inv = basis.inverse();
        return {inv, -(inv * origin)};
    }

    // For rotation and translation only (the transpose is the inverse): cheaper, exact. A camera's
    // view matrix is cameraTransform.inverse().
    constexpr Transform3D inverse() const
    {
        const Basis inv = basis.transposed();
        return {inv, -(inv * origin)};
    }

    // --- Changed copies (Godot's names: plain = about the parent's axes, Local = about its own) --

    constexpr Transform3D translated(Vector3 offset) const { return {basis, origin + offset}; }
    constexpr Transform3D translatedLocal(Vector3 offset) const { return {basis, origin + basis * offset}; }

    constexpr Transform3D rotated(Vector3 axis, int angle) const
    {
        const Basis r = Basis::fromAxisAngle(axis, angle);
        return {r * basis, r * origin};
    }
    constexpr Transform3D rotatedLocal(Vector3 axis, int angle) const
    {
        return {basis.rotatedLocal(axis, angle), origin};
    }

    constexpr Transform3D scaled(Vector3 s) const { return {basis.scaled(s), origin.scaledBy(s)}; }
    constexpr Transform3D scaledLocal(Vector3 s) const { return {basis.scaledLocal(s), origin}; }

    constexpr Transform3D orthonormalized() const { return {basis.orthonormalized(), origin}; }

    // Turned in place to face `target` (a point).
    constexpr Transform3D lookingAt(Vector3 target, Vector3 up = Vector3::UP) const
    {
        return lookingAtFrom(origin, target, up);
    }

    // Blended towards `to` (weight 0..1): position and scale straight, rotation by slerp. Shear is
    // lost.
    constexpr Transform3D interpolateWith(const Transform3D &to, fx12 weight) const
    {
        const Vector3 s0 = basis.getScale(), s1 = to.basis.getScale();
        const Quaternion q = basis.getRotationQuaternion().slerp(to.basis.getRotationQuaternion(), weight);
        return {Basis::fromQuaternion(q).scaledLocal(s0.lerp(s1, weight)), origin.lerp(to.origin, weight)};
    }

    // --- To the hardware ------------------------------------------------------

    // The 12 words of MTX_LOAD_4x3 (gx_matrix.h): the basis columns, then the origin.
    constexpr GxMatrix4x3 toGx() const
    {
        return {{basis.x.x.raw(), basis.x.y.raw(), basis.x.z.raw(), basis.y.x.raw(), basis.y.y.raw(),
                 basis.y.z.raw(), basis.z.x.raw(), basis.z.y.raw(), basis.z.z.raw(), origin.x.raw(),
                 origin.y.raw(), origin.z.raw()}};
    }
};

// A 3x3 matrix of fx12 for rotation, scale and shear in 3D (Godot's Basis).
//
// Stored as its three columns x, y, z: the images of the unit axes. An unscaled node's x column is
// the direction its own right points in its parent's space, y its up, z its back (so -z is where it
// faces). M v = x v.x + y v.y + z v.z.
//
// The DS's geometry engine multiplies a ROW vector by its matrix (v^T H), so its matrix is the
// transpose of ours: the hardware's rows are our columns, sent in the same order (gx_matrix.h).
//
// Every product sums in 64 bits and rounds once per entry (Fixed::fromProductSum).

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/quaternion.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/intrinsics.h"
#include "duality/core/math/scalar/scalar.h"
#include "duality/core/math/scalar/trig.h"

#include <cstdint>

struct Basis
{
    Vector3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; // the identity

    // --- Construction ----------------------------------------------------

    static constexpr Basis fromScale(Vector3 s) { return {{s.x, 0, 0}, {0, s.y, 0}, {0, 0, s.z}}; }

    // A turn by `angle` binary radians about the unit vector `axis`, counter-clockwise when the axis
    // points at the viewer (Rodrigues' formula: c I + s [n]x + (1 - c) n n^T).
    static constexpr Basis fromAxisAngle(Vector3 n, int angle)
    {
        const fx12 c = cosFx(angle), s = sinFx(angle), t = 1 - c;
        return {{t * n.x * n.x + c, t * n.x * n.y + s * n.z, t * n.x * n.z - s * n.y},
                {t * n.x * n.y - s * n.z, t * n.y * n.y + c, t * n.y * n.z + s * n.x},
                {t * n.x * n.z + s * n.y, t * n.y * n.z - s * n.x, t * n.z * n.z + c}};
    }

    // Ry(y) * Rx(x) * Rz(z): Godot's default order YXZ (euler_angles.h).
    static constexpr Basis fromEuler(EulerAngles e)
    {
        const fx12 cx = cosFx(e.x), sx = sinFx(e.x);
        const fx12 cy = cosFx(e.y), sy = sinFx(e.y);
        const fx12 cz = cosFx(e.z), sz = sinFx(e.z);
        const Basis rx{{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}};
        const Basis ry{{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}};
        const Basis rz{{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}};
        return ry * rx * rz;
    }

    // The rotation of a unit quaternion.
    static constexpr Basis fromQuaternion(Quaternion q)
    {
        const fx12 xx = q.x * q.x * 2, yy = q.y * q.y * 2, zz = q.z * q.z * 2;
        const fx12 xy = q.x * q.y * 2, xz = q.x * q.z * 2, yz = q.y * q.z * 2;
        const fx12 wx = q.w * q.x * 2, wy = q.w * q.y * 2, wz = q.w * q.z * 2;
        return {{1 - (yy + zz), xy + wz, xz - wy},
                {xy - wz, 1 - (xx + zz), yz + wx},
                {xz + wy, yz - wx, 1 - (xx + yy)}};
    }

    // A rotation whose forward (-z) points along `target` (a direction, not a point) with its up as
    // close to `up` as it can be. Neither may be zero, nor may they be parallel.
    static constexpr Basis lookingAt(Vector3 target, Vector3 up = Vector3::UP)
    {
        DL_ASSERT(target != Vector3::ZERO, "Basis::lookingAt: the target direction is zero");
        const Vector3 vz = -target.normalized();
        Vector3 vx = up.cross(vz);
        DL_ASSERT(vx != Vector3::ZERO, "Basis::lookingAt: the target direction and up are parallel");
        vx = vx.normalized();
        return {vx, vz.cross(vx), vz};
    }

    constexpr bool operator==(const Basis &) const = default;

    // --- Products --------------------------------------------------------

    // Row i of the matrix: component i of each column.
    constexpr Vector3 row(int i) const
    {
        return i == 0 ? Vector3{x.x, y.x, z.x} : i == 1 ? Vector3{x.y, y.y, z.y} : Vector3{x.z, y.z, z.z};
    }

    constexpr Vector3 operator*(Vector3 v) const { return {row(0).dot(v), row(1).dot(v), row(2).dot(v)}; }

    // (A B) v = A (B v): B applied first. Each column of the product is A times B's column.
    constexpr Basis operator*(const Basis &b) const { return {*this * b.x, *this * b.y, *this * b.z}; }

    constexpr Basis transposed() const { return {row(0), row(1), row(2)}; }

    constexpr fx12 determinant() const { return fx12::fromProductSum(rawDeterminant24()); }

    // The general inverse (the adjugate over the determinant), computed at 2^24 so that small
    // scales stay accurate. Panics if the matrix is singular (a zero scale).
    constexpr Basis inverse() const
    {
        const RawVector3 c0 = rawCross(y, z), c1 = rawCross(z, x), c2 = rawCross(x, y); // the inverse's rows times det
        const int64_t det = rawDeterminant24();
        DL_ASSERT(det != 0, "Basis::inverse of a singular matrix (a scale of zero?)");
        return {{divide(c0.x, det), divide(c1.x, det), divide(c2.x, det)},
                {divide(c0.y, det), divide(c1.y, det), divide(c2.y, det)},
                {divide(c0.z, det), divide(c1.z, det), divide(c2.z, det)}};
    }

    // Where `v` goes when what it is fixed to turns (and scales) from this basis to `to`: to * inverse * v,
    // rounded to the nearest once. Over many small turns the bases' own rounding cancels, so a point carried
    // frame by frame doesn't drift, as it would with a rounded inverse. A singular basis leaves v as it is.
    constexpr Vector3 carriedTo(const Basis &to, Vector3 v) const
    {
        auto dot = [](RawVector3 c, Vector3 u) { return c.x * u.x.raw() + c.y * u.y.raw() + c.z * u.z.raw(); };
        // v in this basis's own axes, as fractions over the determinant (Cramer's rule).
        const RawVector3 yz = rawCross(y, z);
        int64_t det = dot(yz, x);
        int64_t a = dot(yz, v), b = dot(rawCross(z, x), v), c = dot(rawCross(x, y), v);
        if (det == 0)
            return v;
        if (det < 0)
            det = -det, a = -a, b = -b, c = -c;
        while (det >> 36) // room for the products below, with bits to spare
            det >>= 1, a >>= 1, b >>= 1, c >>= 1;
        auto nearest = [&](fx12 tx, fx12 ty, fx12 tz) {
            const int64_t sum = tx.raw() * a + ty.raw() * b + tz.raw() * c;
            return fx12::fromRaw(int32_t(hw::div64by64(sum + (sum < 0 ? -det : det) / 2, det)));
        };
        return {nearest(to.x.x, to.y.x, to.z.x), nearest(to.x.y, to.y.y, to.z.y), nearest(to.x.z, to.y.z, to.z.z)};
    }

    // --- Decomposition ---------------------------------------------------

    // The columns' lengths; all three negative when the basis is mirrored (Godot's rule).
    constexpr Vector3 getScale() const
    {
        const Vector3 s{x.length(), y.length(), z.length()};
        return rawDeterminant24() < 0 ? -s : s;
    }

    // The nearest rotation: columns made unit length and at right angles (Gram-Schmidt, x first).
    constexpr Basis orthonormalized() const
    {
        const Vector3 nx = x.normalized();
        const Vector3 ny = (y - nx * nx.dot(y)).normalized();
        const Vector3 nz = (z - nx * nx.dot(z) - ny * ny.dot(z)).normalized();
        return {nx, ny, nz};
    }

    // The angles of a pure rotation, YXZ (Godot's get_euler). With the basis pointing straight up or
    // down (pitch +-90 degrees), yaw and roll turn about the same axis: roll is reported as 0.
    constexpr EulerAngles getEuler() const
    {
        const fx12 m12 = z.y; // row 1, column 2: -sin(pitch)
        constexpr int32_t NEARLY_ONE = 4096 - 2;
        if (m12.raw() >= NEARLY_ONE)
            return {-8192, -atan2Fx(y.x, x.x), 0};
        if (m12.raw() <= -NEARLY_ONE)
            return {8192, atan2Fx(y.x, x.x), 0};
        return {asinFx(-m12), atan2Fx(z.x, z.z), atan2Fx(x.y, y.y)};
    }

    // The rotation part as a quaternion (Shepperd's method: divide by the largest of four roots).
    // Scale is removed first.
    constexpr Quaternion getRotationQuaternion() const
    {
        const Basis m = orthonormalized();
        const fx12 m00 = m.x.x, m11 = m.y.y, m22 = m.z.z;
        const fx12 trace = m00 + m11 + m22;
        Quaternion q;
        if (trace > 0)
        {
            const fx12 s = sqrtFx(trace + 1) * 2; // 4w
            q = {(m.y.z - m.z.y) / s, (m.z.x - m.x.z) / s, (m.x.y - m.y.x) / s, s / 4};
        }
        else if (m00 > m11 && m00 > m22)
        {
            const fx12 s = sqrtFx(1 + m00 - m11 - m22) * 2; // 4x
            q = {s / 4, (m.y.x + m.x.y) / s, (m.z.x + m.x.z) / s, (m.y.z - m.z.y) / s};
        }
        else if (m11 > m22)
        {
            const fx12 s = sqrtFx(1 + m11 - m00 - m22) * 2; // 4y
            q = {(m.y.x + m.x.y) / s, s / 4, (m.z.y + m.y.z) / s, (m.z.x - m.x.z) / s};
        }
        else
        {
            const fx12 s = sqrtFx(1 + m22 - m00 - m11) * 2; // 4z
            q = {(m.z.x + m.x.z) / s, (m.z.y + m.y.z) / s, s / 4, (m.x.y - m.y.x) / s};
        }
        return q.normalized();
    }

    // --- Changed copies (Godot's names) -----------------------------------

    // Turned about an axis of the parent's space (applied after this basis).
    constexpr Basis rotated(Vector3 axis, int angle) const { return fromAxisAngle(axis, angle) * *this; }
    // Turned about an axis of its own space (applied before).
    constexpr Basis rotatedLocal(Vector3 axis, int angle) const { return *this * fromAxisAngle(axis, angle); }
    // Scaled along the parent's axes / its own axes.
    constexpr Basis scaled(Vector3 s) const { return fromScale(s) * *this; }
    constexpr Basis scaledLocal(Vector3 s) const { return *this * fromScale(s); }

private:
    struct RawVector3 // a cross product at scale 2^24, unshifted
    {
        int64_t x, y, z;
    };

    static constexpr RawVector3 rawCross(Vector3 a, Vector3 b)
    {
        return {int64_t(a.y.raw()) * b.z.raw() - int64_t(a.z.raw()) * b.y.raw(),
                int64_t(a.z.raw()) * b.x.raw() - int64_t(a.x.raw()) * b.z.raw(),
                int64_t(a.x.raw()) * b.y.raw() - int64_t(a.y.raw()) * b.x.raw()};
    }

    // x . (y x z) at scale 2^24. Entries up to about 180 (raw 2^19.5) fit.
    constexpr int64_t rawDeterminant24() const
    {
        const RawVector3 c = rawCross(y, z);
        return (x.x.raw() * c.x + x.y.raw() * c.y + x.z.raw() * c.z) >> fx12::FRAC_BITS;
    }

    // An adjugate entry (2^24) over the determinant (2^24), as fx12.
    static constexpr fx12 divide(int64_t cofactor, int64_t det)
    {
        DL_ASSERT(cofactor < (int64_t(1) << 50) && cofactor > -(int64_t(1) << 50), "Basis::inverse: entries too large");
        return fx12::fromRaw(int32_t(hw::div64by64(cofactor << fx12::FRAC_BITS, det)));
    }
};

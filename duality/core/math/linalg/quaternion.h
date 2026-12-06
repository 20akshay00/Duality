// A rotation as a unit quaternion (x, y, z, w) of fx12: for a turn by angle a about the unit axis n,
// (x, y, z) = n sin(a/2) and w = cos(a/2). Four numbers instead of a basis's nine, and the one form
// that blends smoothly between two rotations (slerp), which animation needs. q and -q are the same
// rotation.
//
// fx12 gives each component 1/4096, so a rotation is good to about 0.03 degrees; long chains of
// products should be normalized now and then.

#pragma once

#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/trig.h"

#include <cstdint>

struct Quaternion
{
    fx12 x = 0, y = 0, z = 0, w = 1; // the identity: no rotation

    // A turn by `angle` binary radians about the unit vector `axis` (counter-clockwise when the axis
    // points at the viewer).
    static constexpr Quaternion fromAxisAngle(Vector3 axis, int angle)
    {
        const fx12 s = sinFx(angle / 2), c = cosFx(angle / 2);
        return {axis.x * s, axis.y * s, axis.z * s, c};
    }

    constexpr bool operator==(const Quaternion &) const = default;

    // The rotation `o` followed by this one (like matrix products: (a * b) v = a (b v)).
    constexpr Quaternion operator*(const Quaternion &o) const
    {
        return {sum4(w, o.x, x, o.w, y, o.z, -z, o.y),
                sum4(w, o.y, y, o.w, z, o.x, -x, o.z),
                sum4(w, o.z, z, o.w, x, o.y, -y, o.x),
                sum4(w, o.w, -x, o.x, -y, o.y, -z, o.z)};
    }

    // Rotates a vector: v + 2w (u x v) + 2 u x (u x v), with u = (x, y, z).
    constexpr Vector3 operator*(Vector3 v) const
    {
        const Vector3 u{x, y, z};
        const Vector3 uv = u.cross(v);
        return v + (uv * w + u.cross(uv)) * 2;
    }

    constexpr int64_t rawDot(const Quaternion &o) const
    {
        return int64_t(x.raw()) * o.x.raw() + int64_t(y.raw()) * o.y.raw() + int64_t(z.raw()) * o.z.raw() +
               int64_t(w.raw()) * o.w.raw();
    }
    constexpr fx12 dot(const Quaternion &o) const { return fx12::fromProductSum(rawDot(o)); }

    constexpr fx12 length() const { return fx12::fromRaw(int32_t(hw::sqrt64(uint64_t(rawDot(*this))))); }

    constexpr Quaternion normalized() const
    {
        const fx12 len = length();
        return len == 0 ? Quaternion{} : Quaternion{x / len, y / len, z / len, w / len};
    }

    // The opposite rotation (the conjugate, which is the inverse of a unit quaternion).
    constexpr Quaternion inverse() const { return {-x, -y, -z, w}; }

    // The turn's size in binary radians, 0..32768, and its axis (unit; RIGHT when there is no turn).
    constexpr int getAngle() const { return 2 * acosFx(w); }
    constexpr Vector3 getAxis() const
    {
        const Vector3 u{x, y, z};
        return u.lengthSquared() == 0 ? Vector3::RIGHT : u.normalized();
    }

    // Spherical blend at constant angular speed: weight 0 gives this, 1 gives `to`, along the shorter
    // way round. Nearly equal rotations fall back to a normalized straight blend (sin(angle) ~ 0).
    constexpr Quaternion slerp(Quaternion to, fx12 weight) const
    {
        fx12 cosAngle = dot(to);
        if (cosAngle < 0) // q and -q are the same rotation: take the nearer one
        {
            cosAngle = -cosAngle;
            to = {-to.x, -to.y, -to.z, -to.w};
        }
        fx12 fromWeight = 1 - weight, toWeight = weight;
        if (cosAngle < 0.999_fx)
        {
            const int angle = acosFx(cosAngle);
            const fx12 sinAngle = sinFx(angle);
            fromWeight = sinFx(int((int64_t(angle) * fromWeight.raw()) >> fx12::FRAC_BITS)) / sinAngle;
            toWeight = sinFx(int((int64_t(angle) * toWeight.raw()) >> fx12::FRAC_BITS)) / sinAngle;
        }
        const Quaternion blend{x * fromWeight + to.x * toWeight, y * fromWeight + to.y * toWeight,
                               z * fromWeight + to.z * toWeight, w * fromWeight + to.w * toWeight};
        return blend.normalized();
    }

private:
    // a*b + c*d + e*f + g*h in one 64-bit sum, rounded once.
    static constexpr fx12 sum4(fx12 a, fx12 b, fx12 c, fx12 d, fx12 e, fx12 f, fx12 g, fx12 h)
    {
        return fx12::fromProductSum(int64_t(a.raw()) * b.raw() + int64_t(c.raw()) * d.raw() +
                                    int64_t(e.raw()) * f.raw() + int64_t(g.raw()) * h.raw());
    }
};

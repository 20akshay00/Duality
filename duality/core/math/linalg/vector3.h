// 3D vector of fx12.
//
// Axes (Godot's, and the DS geometry engine's): right-handed, x right, y UP, z towards the viewer,
// so a camera looks down -z. 1 unit = 1 metre. (2D is different: y points down there.)
//
// Products of two fx12 values are summed in 64 bits and rounded once (Fixed::fromProductSum), so a
// dot product is off by at most half a step, not three steps.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/intrinsics.h"

#include <cstdint>

struct Vector3
{
    fx12 x, y, z;

    // Godot's named directions. Declared here, defined below the struct: inside its own braces the
    // type is still incomplete, so a constant of type Vector3 can't be defined there.
    static const Vector3 ZERO, ONE, RIGHT, LEFT, UP, DOWN, FORWARD, BACK;

    constexpr Vector3 operator-() const { return {-x, -y, -z}; }

    constexpr Vector3 &operator+=(Vector3 o) { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vector3 &operator-=(Vector3 o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    constexpr Vector3 &operator*=(fx12 k) { x *= k; y *= k; z *= k; return *this; }
    constexpr Vector3 &operator*=(int k)  { x *= k; y *= k; z *= k; return *this; }
    constexpr Vector3 &operator/=(fx12 k) { x /= k; y /= k; z /= k; return *this; }
    constexpr Vector3 &operator/=(int k)  { x /= k; y /= k; z /= k; return *this; }

    friend constexpr Vector3 operator+(Vector3 a, Vector3 b) { return a += b; }
    friend constexpr Vector3 operator-(Vector3 a, Vector3 b) { return a -= b; }
    friend constexpr Vector3 operator*(Vector3 v, fx12 k) { return v *= k; }
    friend constexpr Vector3 operator*(fx12 k, Vector3 v) { return v *= k; }
    friend constexpr Vector3 operator*(Vector3 v, int k)  { return v *= k; }
    friend constexpr Vector3 operator*(int k, Vector3 v)  { return v *= k; }
    friend constexpr Vector3 operator/(Vector3 v, fx12 k) { return v /= k; }
    friend constexpr Vector3 operator/(Vector3 v, int k)  { return v /= k; }

    constexpr bool operator==(const Vector3 &) const = default;

    // Component by component (Godot's Vector3 * Vector3): a scale applied to a point.
    constexpr Vector3 scaledBy(Vector3 s) const { return {x * s.x, y * s.y, z * s.z}; }

    // X*X' + Y*Y' + Z*Z' of the raw integers: the dot product at scale 2^24, in 64 bits.
    constexpr int64_t rawDot(Vector3 o) const
    {
        return int64_t(x.raw()) * o.x.raw() + int64_t(y.raw()) * o.y.raw() + int64_t(z.raw()) * o.z.raw();
    }

    constexpr fx12 dot(Vector3 o) const { return fx12::fromProductSum(rawDot(o)); }

    // Perpendicular to both, length |a||b|sin(angle); right-handed: RIGHT.cross(UP) == BACK.
    constexpr Vector3 cross(Vector3 o) const
    {
        return {rawDifference(y, o.z, z, o.y), rawDifference(z, o.x, x, o.z), rawDifference(x, o.y, y, o.x)};
    }

    // |v|^2 overflows fx12 (max ~524288) once |v| exceeds ~724, so it is checked.
    constexpr fx12 lengthSquared() const
    {
        const int64_t sq = rawDot(*this) >> fx12::FRAC_BITS;
        DL_ASSERT(sq <= INT32_MAX, "Vector3::lengthSquared overflow");
        return fx12::fromRaw(int32_t(sq));
    }

    // Safe for any vector: the square root of a scale-2^24 number has scale 2^12.
    constexpr fx12 length() const { return fx12::fromRaw(int32_t(hw::sqrt64(uint64_t(rawDot(*this))))); }

    // Unit vector in the same direction; the zero vector stays zero.
    constexpr Vector3 normalized() const
    {
        const fx12 len = length();
        return len == 0 ? Vector3{} : *this / len;
    }

    constexpr fx12 distanceTo(Vector3 o) const { return (o - *this).length(); }

    // Straight-line blend: weight 0 gives this, 1 gives `to`.
    constexpr Vector3 lerp(Vector3 to, fx12 weight) const { return *this + (to - *this) * weight; }

    // Off a surface with unit normal n (Godot's names): bounce reflects the part into the surface,
    // slide removes it.
    constexpr Vector3 bounce(Vector3 n) const { return *this - n * (dot(n) * 2); }
    constexpr Vector3 slide(Vector3 n) const { return *this - n * dot(n); }

private:
    // a*b - c*d in one 64-bit sum, rounded once.
    static constexpr fx12 rawDifference(fx12 a, fx12 b, fx12 c, fx12 d)
    {
        return fx12::fromProductSum(int64_t(a.raw()) * b.raw() - int64_t(c.raw()) * d.raw());
    }
};

inline constexpr Vector3 Vector3::ZERO{0, 0, 0};
inline constexpr Vector3 Vector3::ONE{1, 1, 1};
inline constexpr Vector3 Vector3::RIGHT{1, 0, 0};
inline constexpr Vector3 Vector3::LEFT{-1, 0, 0};
inline constexpr Vector3 Vector3::UP{0, 1, 0};
inline constexpr Vector3 Vector3::DOWN{0, -1, 0};
inline constexpr Vector3 Vector3::FORWARD{0, 0, -1}; // where an unrotated camera looks
inline constexpr Vector3 Vector3::BACK{0, 0, 1};

// A run of 3D points kept elsewhere (a view, not a copy): a 3D path's points, as a Point3List
// property passes them (nodes/object/registry.h).
struct Point3List
{
    const Vector3 *points = nullptr;
    int count = 0;
};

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
#include "duality/core/math/scalar/number_functions.h"

#include <cstdint>

/// @page Vector3
/// A 3D vector of three fx12: positions, velocities, directions, in metres.
///
/// x grows to the right, y grows UP, and z grows towards the viewer, so an unrotated camera looks
/// along -z. (In 2D, y grows down.)
///
///     Vector3 velocity = Vector3::FORWARD * 0.1;            // 10 cm a frame, away from the viewer
///     position += velocity;
///     if (position.distanceTo(door) < 2) ...                // within 2 metres
///     position = position.moveToward(home, 0.05);           // 5 cm closer, and never past it
///
/// `Vector3::ZERO`, `ONE`, `RIGHT`, `LEFT`, `UP`, `DOWN`, `FORWARD` (0, 0, -1) and `BACK` are ready-made.
///
/// Arithmetic: `+ -` between vectors, `* /` by an fx12 or an int (on either side for `*`),
/// their `+= -= *= /=` forms, unary `-`, and `== !=`.

struct Vector3
{
    /// The components: x to the right, y up, z towards the viewer.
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

    /// The vector multiplied by `s` component by component: a scale applied to a point.
    constexpr Vector3 scaledBy(Vector3 s) const { return {x * s.x, y * s.y, z * s.z}; }

    // X*X' + Y*Y' + Z*Z' of the raw integers: the dot product at scale 2^24, in 64 bits.
    constexpr int64_t rawDot(Vector3 o) const
    {
        return int64_t(x.raw()) * o.x.raw() + int64_t(y.raw()) * o.y.raw() + int64_t(z.raw()) * o.z.raw();
    }

    /// The dot product: positive when the two point the same way, 0 at right angles.
    constexpr fx12 dot(Vector3 o) const { return fx12::fromProductSum(rawDot(o)); }

    // Right-handed.
    /// The cross product, a vector at right angles to both: `RIGHT.cross(UP)` is `BACK`.
    constexpr Vector3 cross(Vector3 o) const
    {
        return {rawDifference(y, o.z, z, o.y), rawDifference(z, o.x, x, o.z), rawDifference(x, o.y, y, o.x)};
    }

    // |v|^2 overflows fx12 (max ~524288) once |v| exceeds ~724, so it is checked.
    /// The squared length: cheaper than length() for comparing distances.
    ///
    /// Only for lengths up to about 724: a longer vector's square doesn't fit in an fx12 and
    /// panics. length() works for any vector.
    constexpr fx12 lengthSquared() const
    {
        const int64_t sq = rawDot(*this) >> fx12::FRAC_BITS;
        DL_ASSERT(sq <= INT32_MAX, "Vector3::lengthSquared overflow");
        return fx12::fromRaw(int32_t(sq));
    }

    // Safe for any vector: the square root of a scale-2^24 number has scale 2^12.
    /// The length. Works for any vector (the DS computes the square root in hardware).
    constexpr fx12 length() const { return fx12::fromRaw(int32_t(hw::sqrt64(uint64_t(rawDot(*this))))); }

    /// The vector of length 1 in the same direction; the zero vector stays zero.
    constexpr Vector3 normalized() const
    {
        const fx12 len = length();
        return len == 0 ? Vector3{} : *this / len;
    }

    /// The distance to the point `o`. Works for any two points.
    constexpr fx12 distanceTo(Vector3 o) const { return (o - *this).length(); }
    /// The vector of length 1 that points from here to the point `to`; zero if they are the same.
    constexpr Vector3 directionTo(Vector3 to) const { return (to - *this).normalized(); }

    /// The point `weight` of the way from here to `to`: 0 gives this, 1 gives `to`.
    constexpr Vector3 lerp(Vector3 to, fx12 weight) const { return *this + (to - *this) * weight; }
    /// This point moved towards `to` by `step` metres, in a straight line, without going past it.
    constexpr Vector3 moveToward(Vector3 to, fx12 step) const
    {
        const Vector3 way = to - *this;
        const fx12 distance = way.length();
        return distance <= step ? to : *this + way.scaledByRatio(step, distance);
    }

    /// The vector, shortened to `longest` if it is longer: a top speed in every direction.
    constexpr Vector3 limitLength(fx12 longest) const
    {
        const fx12 len = length();
        return len <= longest ? *this : scaledByRatio(longest, len);
    }
    /// Each component kept between those of `low` and `high`: a point kept inside a box.
    constexpr Vector3 clamp(Vector3 low, Vector3 high) const
    {
        return {::clamp(x, low.x, high.x), ::clamp(y, low.y, high.y), ::clamp(z, low.z, high.z)};
    }

    /// The vector bounced off a surface whose normal is `n` (length 1): the part into the surface
    /// is reversed, as a ball off a wall.
    constexpr Vector3 bounce(Vector3 n) const { return *this - n * (dot(n) * 2); }
    /// The vector slid along a surface whose normal is `n` (length 1): the part into the surface is
    /// removed.
    constexpr Vector3 slide(Vector3 n) const { return *this - n * dot(n); }

private:
    // The vector times num / den, multiplied first (Vector2's has the reason).
    constexpr Vector3 scaledByRatio(fx12 num, fx12 den) const
    {
        auto scale = [&](fx12 c) { return fx12::fromRaw(hw::div64(int64_t(c.raw()) * num.raw(), den.raw())); };
        return {scale(x), scale(y), scale(z)};
    }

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

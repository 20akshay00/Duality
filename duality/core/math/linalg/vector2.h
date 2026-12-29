// 2D vector of fx12.
//
// Engine convention throughout the engine: x right, y DOWN.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/scalar/fixed.h"
#include "duality/core/math/scalar/intrinsics.h"
#include "duality/core/math/scalar/number_functions.h"
#include "duality/core/math/scalar/trig.h"

#include <cstdint>

/// @page Vector2
/// A 2D vector of two fx12: positions, velocities, offsets, in pixels.
///
/// x grows to the right and y grows DOWN the screen.
///
///     Vector2 position{100, 50};
///     Vector2 velocity = Vector2{3, -2}.normalized() * 4; // 4 pixels a frame, up and right
///     position += velocity;
///     if (position.distanceTo(target) < 8) ...             // within 8 pixels
///     position = position.moveToward(target, 2);           // 2 pixels closer, and never past it
///
/// `Vector2::ZERO`, `ONE`, `RIGHT`, `LEFT`, `UP` (0, -1) and `DOWN` (0, 1) are ready-made.
///
/// Arithmetic: `+ -` between vectors, `* /` by an fx12 or an int (on either side for `*`),
/// their `+= -= *= /=` forms, unary `-`, and `== !=`.

struct Vector2
{
    /// The components: x to the right, y down.
    fx12 x, y;

    // Godot's named directions, defined below the struct (its type is incomplete in here).
    static const Vector2 ZERO, ONE, RIGHT, LEFT, UP, DOWN;

    /// The vector of length 1 that points along `angle`, in angle units: `{1, 0}` for 0, and
    /// `{0, 1}`, down the screen, for a quarter turn (8192).
    static constexpr Vector2 fromAngle(int angle) { return {cosFx(angle), sinFx(angle)}; }

    /// The opposite vector.
    constexpr Vector2 operator-() const { return {-x, -y}; }

    /// Adds `o`.
    constexpr Vector2 &operator+=(Vector2 o) { x += o.x; y += o.y; return *this; }
    /// Subtracts `o`.
    constexpr Vector2 &operator-=(Vector2 o) { x -= o.x; y -= o.y; return *this; }
    /// Scales by `k`.
    constexpr Vector2 &operator*=(fx12 k) { x *= k; y *= k; return *this; }
    /// Scales by the int `k`.
    constexpr Vector2 &operator*=(int k)  { x *= k; y *= k; return *this; }
    /// Divides both components by `k`.
    constexpr Vector2 &operator/=(fx12 k) { x /= k; y /= k; return *this; }
    /// Divides both components by the int `k`.
    constexpr Vector2 &operator/=(int k)  { x /= k; y /= k; return *this; }

    /// The sum.
    friend constexpr Vector2 operator+(Vector2 a, Vector2 b) { return a += b; }
    /// The difference: `b - a` points from a to b.
    friend constexpr Vector2 operator-(Vector2 a, Vector2 b) { return a -= b; }
    /// The vector scaled by `k`.
    friend constexpr Vector2 operator*(Vector2 v, fx12 k) { return v *= k; }
    /// The vector scaled by `k`.
    friend constexpr Vector2 operator*(fx12 k, Vector2 v) { return v *= k; }
    /// The vector scaled by the int `k`.
    friend constexpr Vector2 operator*(Vector2 v, int k)  { return v *= k; }
    /// The vector scaled by the int `k`.
    friend constexpr Vector2 operator*(int k, Vector2 v)  { return v *= k; }
    /// The vector divided by `k`.
    friend constexpr Vector2 operator/(Vector2 v, fx12 k) { return v /= k; }
    /// The vector divided by the int `k`.
    friend constexpr Vector2 operator/(Vector2 v, int k)  { return v /= k; }

    /// True if both components are equal (gives `==` and `!=`).
    constexpr bool operator==(const Vector2 &) const = default;

    /// The dot product, x*o.x + y*o.y: positive when the two point the same way, 0 at right angles.
    constexpr fx12 dot(Vector2 o) const { return x * o.x + y * o.y; }
    /// The cross product's size, x*o.y - y*o.x: positive when `o` is clockwise from this vector on
    /// screen.
    constexpr fx12 cross(Vector2 o) const { return x * o.y - y * o.x; } // z-component of the 3D cross product

    // |v|^2 overflows fx12 (max ~524288) once |v| exceeds ~724, so it is checked.
    /// The squared length: cheaper than length() for comparing distances.
    ///
    /// Only for lengths up to about 724: a longer vector's square doesn't fit in an fx12 and
    /// panics. length() works for any vector.
    constexpr fx12 lengthSquared() const
    {
        int64_t sq = rawSumOfSquares() >> fx12::FRAC_BITS; // scale 2^24 -> 2^12
        DL_ASSERT(sq <= INT32_MAX, "Vector2::lengthSquared overflow");
        return fx12::fromRaw(int32_t(sq));
    }

    // Safe for any vector: sqrt of a scale-2^24 number has scale 2^12 = fx12.
    /// The length. Works for any vector (the DS computes the square root in hardware).
    constexpr fx12 length() const
    {
        uint64_t sq = uint64_t(rawSumOfSquares());
        uint32_t root = hw::sqrt64(sq); // DS: hardware square root unit
        return fx12::fromRaw(int32_t(root));
    }

    /// The vector of length 1 in the same direction; the zero vector stays zero.
    constexpr Vector2 normalized() const
    {
        fx12 len = length();
        return len == 0 ? Vector2{} : *this / len;
    }

    /// The distance to the point `to`. Works for any two points.
    constexpr fx12 distanceTo(Vector2 to) const { return (to - *this).length(); }
    /// The vector of length 1 that points from here to the point `to`; zero if they are the same.
    constexpr Vector2 directionTo(Vector2 to) const { return (to - *this).normalized(); }

    /// The direction as an angle, clockwise on screen from pointing right, in angle units: -16384 to
    /// 16384. The angle of the zero vector is 0.
    constexpr int angle() const { return atan2Fx(y, x); }
    /// The turn from this direction to that of `o`, the short way round, positive clockwise on screen.
    constexpr int angleTo(Vector2 o) const { return angleDifference(angle(), o.angle()); }
    /// The angle of the line from here to the point `to`: a node's `rotation` that makes it point there.
    constexpr int angleToPoint(Vector2 to) const { return (to - *this).angle(); }

    /// The point `weight` of the way from here to `to`: 0 gives this, 1 gives `to`.
    constexpr Vector2 lerp(Vector2 to, fx12 weight) const { return *this + (to - *this) * weight; }
    /// This point moved towards `to` by `step` pixels, in a straight line, without going past it.
    constexpr Vector2 moveToward(Vector2 to, fx12 step) const
    {
        const Vector2 way = to - *this;
        const fx12 distance = way.length();
        return distance <= step ? to : *this + way.scaledByRatio(step, distance);
    }

    /// The vector, shortened to `longest` if it is longer: a top speed in every direction.
    constexpr Vector2 limitLength(fx12 longest) const
    {
        const fx12 len = length();
        return len <= longest ? *this : scaledByRatio(longest, len);
    }
    /// Each component kept between those of `low` and `high`: a point kept inside a rectangle.
    constexpr Vector2 clamp(Vector2 low, Vector2 high) const
    {
        return {::clamp(x, low.x, high.x), ::clamp(y, low.y, high.y)};
    }
    /// The vector turned a quarter turn anticlockwise on screen: `RIGHT` becomes `UP`.
    constexpr Vector2 orthogonal() const { return {y, -x}; }

    // Off a surface with unit normal n (Godot's names): bounce reflects the part
    // into the surface, slide removes it.
    /// The vector bounced off a surface whose normal is `n` (length 1): the part into the surface
    /// is reversed, as a ball off a wall.
    constexpr Vector2 bounce(Vector2 n) const { return *this - n * (dot(n) * 2); }
    /// The vector slid along a surface whose normal is `n` (length 1): the part into the surface is
    /// removed.
    constexpr Vector2 slide(Vector2 n) const { return *this - n * dot(n); }

    // The vector times t, each component rounded towards zero: up to a contact or just short of it, where
    // fx12's product rounds down and would end a little past one on a negative motion.
    constexpr Vector2 scaledTowardZero(fx12 t) const
    {
        auto scale = [&](fx12 c) { return fx12::fromRaw(int32_t(int64_t(c.raw()) * t.raw() / fx12::ONE)); };
        return {scale(x), scale(y)};
    }

    /// The vector rotated clockwise on screen by `angle`, in angle units: 32768 is a full turn
    /// (8192 a quarter).
    constexpr Vector2 rotated(int angle) const
    {
        fx12 c = cosFx(angle), s = sinFx(angle);
        return {x * c - y * s, x * s + y * c};
    }

private:
    // The vector times num / den, multiplied first: the ratio itself, as an fx12, would be too coarse
    // for a short step along a long way.
    constexpr Vector2 scaledByRatio(fx12 num, fx12 den) const
    {
        auto scale = [&](fx12 c) { return fx12::fromRaw(hw::div64(int64_t(c.raw()) * num.raw(), den.raw())); };
        return {scale(x), scale(y)};
    }

    // X^2 + Y^2 of the raw integers, in 64 bits (so no overflow): |v|^2 at scale 2^24.
    constexpr int64_t rawSumOfSquares() const
    {
        return int64_t(x.raw()) * x.raw() + int64_t(y.raw()) * y.raw();
    }
};

inline constexpr Vector2 Vector2::ZERO{0, 0};
inline constexpr Vector2 Vector2::ONE{1, 1};
inline constexpr Vector2 Vector2::RIGHT{1, 0};
inline constexpr Vector2 Vector2::LEFT{-1, 0};
inline constexpr Vector2 Vector2::UP{0, -1}; // y grows down the screen
inline constexpr Vector2 Vector2::DOWN{0, 1};

// A run of points kept elsewhere (a view, not a copy): a polygon's corners, as a
// PointList property passes them (nodes/object/registry.h).
struct PointList
{
    const Vector2 *points = nullptr;
    int count = 0;
};

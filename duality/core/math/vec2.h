// 2D vector of fx12.
//
// Screen convention throughout the engine: x right, y DOWN.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/fixed.h"

#include <cstdint>
#include <type_traits>

namespace detail {

// floor(sqrt(n)) by the bitwise method; used only for compile-time evaluation.
// At run time the DS hardware square-root unit does this instead.
constexpr uint32_t isqrt64(uint64_t n)
{
    uint64_t root = 0;
    uint64_t bit = uint64_t(1) << 62;
    while (bit > n)
        bit >>= 2;
    while (bit != 0)
    {
        if (n >= root + bit)
        {
            n -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
        bit >>= 2;
    }
    return uint32_t(root);
}

} // namespace detail

struct Vec2
{
    fx12 x, y;

    constexpr Vec2 operator-() const { return {-x, -y}; }

    constexpr Vec2 &operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    constexpr Vec2 &operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr Vec2 &operator*=(fx12 k) { x *= k; y *= k; return *this; }
    constexpr Vec2 &operator*=(int k)  { x *= k; y *= k; return *this; }
    constexpr Vec2 &operator/=(fx12 k) { x /= k; y /= k; return *this; }
    constexpr Vec2 &operator/=(int k)  { x /= k; y /= k; return *this; }

    friend constexpr Vec2 operator+(Vec2 a, Vec2 b) { return a += b; }
    friend constexpr Vec2 operator-(Vec2 a, Vec2 b) { return a -= b; }
    friend constexpr Vec2 operator*(Vec2 v, fx12 k) { return v *= k; }
    friend constexpr Vec2 operator*(fx12 k, Vec2 v) { return v *= k; }
    friend constexpr Vec2 operator*(Vec2 v, int k)  { return v *= k; }
    friend constexpr Vec2 operator*(int k, Vec2 v)  { return v *= k; }
    friend constexpr Vec2 operator/(Vec2 v, fx12 k) { return v /= k; }
    friend constexpr Vec2 operator/(Vec2 v, int k)  { return v /= k; }

    constexpr bool operator==(const Vec2 &) const = default;

    constexpr fx12 dot(Vec2 o) const { return x * o.x + y * o.y; }
    constexpr fx12 cross(Vec2 o) const { return x * o.y - y * o.x; } // z-component of the 3D cross product

    // |v|^2 overflows fx12 (max ~524288) once |v| exceeds ~724, so it is checked.
    constexpr fx12 lengthSquared() const
    {
        int64_t sq = rawSumOfSquares() >> fx12::FRAC_BITS; // scale 2^24 -> 2^12
        DL_ASSERT(sq <= INT32_MAX, "Vec2::lengthSquared overflow");
        return fx12::fromRaw(int32_t(sq));
    }

    // Safe for any vector: sqrt of a scale-2^24 number has scale 2^12 = fx12.
    constexpr fx12 length() const
    {
        uint64_t sq = uint64_t(rawSumOfSquares());
        uint32_t root = std::is_constant_evaluated() ? detail::isqrt64(sq) : sqrt64(sq);
        return fx12::fromRaw(int32_t(root));
    }

    // Unit vector in the same direction; the zero vector stays zero.
    constexpr Vec2 normalized() const
    {
        fx12 len = length();
        return len == 0 ? Vec2{} : *this / len;
    }

    // Rotation by `angle` binary radians (32768 = full turn); clockwise on screen.
    Vec2 rotated(int angle) const
    {
        fx12 c = cosFx(angle), s = sinFx(angle);
        return {x * c - y * s, x * s + y * c};
    }

private:
    // X^2 + Y^2 of the raw integers, in 64 bits (so no overflow): |v|^2 at scale 2^24.
    constexpr int64_t rawSumOfSquares() const
    {
        return int64_t(x.raw()) * x.raw() + int64_t(y.raw()) * y.raw();
    }
};

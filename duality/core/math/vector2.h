// 2D vector of fx12.
//
// Engine convention throughout the engine: x right, y DOWN.

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/fixed.h"
#include "duality/core/math/intrinsics.h"
#include "duality/core/math/trig.h"

#include <cstdint>

struct Vector2
{
    fx12 x, y;

    constexpr Vector2 operator-() const { return {-x, -y}; }

    constexpr Vector2 &operator+=(Vector2 o) { x += o.x; y += o.y; return *this; }
    constexpr Vector2 &operator-=(Vector2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr Vector2 &operator*=(fx12 k) { x *= k; y *= k; return *this; }
    constexpr Vector2 &operator*=(int k)  { x *= k; y *= k; return *this; }
    constexpr Vector2 &operator/=(fx12 k) { x /= k; y /= k; return *this; }
    constexpr Vector2 &operator/=(int k)  { x /= k; y /= k; return *this; }

    friend constexpr Vector2 operator+(Vector2 a, Vector2 b) { return a += b; }
    friend constexpr Vector2 operator-(Vector2 a, Vector2 b) { return a -= b; }
    friend constexpr Vector2 operator*(Vector2 v, fx12 k) { return v *= k; }
    friend constexpr Vector2 operator*(fx12 k, Vector2 v) { return v *= k; }
    friend constexpr Vector2 operator*(Vector2 v, int k)  { return v *= k; }
    friend constexpr Vector2 operator*(int k, Vector2 v)  { return v *= k; }
    friend constexpr Vector2 operator/(Vector2 v, fx12 k) { return v /= k; }
    friend constexpr Vector2 operator/(Vector2 v, int k)  { return v /= k; }

    constexpr bool operator==(const Vector2 &) const = default;

    constexpr fx12 dot(Vector2 o) const { return x * o.x + y * o.y; }
    constexpr fx12 cross(Vector2 o) const { return x * o.y - y * o.x; } // z-component of the 3D cross product

    // |v|^2 overflows fx12 (max ~524288) once |v| exceeds ~724, so it is checked.
    constexpr fx12 lengthSquared() const
    {
        int64_t sq = rawSumOfSquares() >> fx12::FRAC_BITS; // scale 2^24 -> 2^12
        DL_ASSERT(sq <= INT32_MAX, "Vector2::lengthSquared overflow");
        return fx12::fromRaw(int32_t(sq));
    }

    // Safe for any vector: sqrt of a scale-2^24 number has scale 2^12 = fx12.
    constexpr fx12 length() const
    {
        uint64_t sq = uint64_t(rawSumOfSquares());
        uint32_t root = hw::sqrt64(sq); // DS: hardware square root unit
        return fx12::fromRaw(int32_t(root));
    }

    // Unit vector in the same direction; the zero vector stays zero.
    constexpr Vector2 normalized() const
    {
        fx12 len = length();
        return len == 0 ? Vector2{} : *this / len;
    }

    // Off a surface with unit normal n (Godot's names): bounce reflects the part
    // into the surface, slide removes it.
    constexpr Vector2 bounce(Vector2 n) const { return *this - n * (dot(n) * 2); }
    constexpr Vector2 slide(Vector2 n) const { return *this - n * dot(n); }

    // Rotation by `angle` binary radians (32768 = full turn); clockwise on screen.
    constexpr Vector2 rotated(int angle) const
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

// A run of points kept elsewhere (a view, not a copy): a polygon's corners, as a
// PointList property passes them (nodes/object/registry.h).
struct PointList
{
    const Vector2 *points = nullptr;
    int count = 0;
};

// 4D vector of fx12: a column of a Projection, or a point in clip space (x, y, z, w), where the
// geometry engine keeps what lies within -w..w on every axis and divides by w to reach the screen.

#pragma once

#include "duality/core/math/linalg/vector3.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

struct Vector4
{
    fx12 x, y, z, w;

    constexpr Vector4 &operator+=(Vector4 o) { x += o.x; y += o.y; z += o.z; w += o.w; return *this; }
    constexpr Vector4 &operator-=(Vector4 o) { x -= o.x; y -= o.y; z -= o.z; w -= o.w; return *this; }
    constexpr Vector4 &operator*=(fx12 k) { x *= k; y *= k; z *= k; w *= k; return *this; }

    friend constexpr Vector4 operator+(Vector4 a, Vector4 b) { return a += b; }
    friend constexpr Vector4 operator-(Vector4 a, Vector4 b) { return a -= b; }
    friend constexpr Vector4 operator*(Vector4 v, fx12 k) { return v *= k; }

    constexpr bool operator==(const Vector4 &) const = default;

    // The dot product at scale 2^24, in 64 bits.
    constexpr int64_t rawDot(Vector4 o) const
    {
        return int64_t(x.raw()) * o.x.raw() + int64_t(y.raw()) * o.y.raw() + int64_t(z.raw()) * o.z.raw() +
               int64_t(w.raw()) * o.w.raw();
    }

    constexpr Vector3 xyz() const { return {x, y, z}; }
};

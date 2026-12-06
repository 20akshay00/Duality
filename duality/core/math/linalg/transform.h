// 2D affine transform: p -> M p + origin, with M = [a b; c d].
//
// A node's local transform maps its own coordinates into its parent's.
// Composition: global(child) = global(parent) * local(child).
// Convention: x right, y down; positive rotation is clockwise on screen (as in Godot).

#pragma once

#include "duality/core/assert.h"
#include "duality/core/math/linalg/vector2.h"

struct Transform2D
{
    fx12 a = 1, b = 0;
    fx12 c = 0, d = 1;
    Vector2 origin;

    // M = R(angle) * S(scale): scale first, then rotate, then translate.
    // (make() takes cos/sin directly; fromTRS() computes them from an angle.)
    static constexpr Transform2D make(Vector2 position, fx12 cosA, fx12 sinA, Vector2 scale)
    {
        return {cosA * scale.x, -sinA * scale.y,
                sinA * scale.x,  cosA * scale.y,
                position};
    }

    // angle in binary radians (32768 = full turn).
    static constexpr Transform2D fromTRS(Vector2 position, int angle, Vector2 scale)
    {
        return make(position, cosFx(angle), sinFx(angle), scale);
    }

    // Transform a point (rotation, scale and translation).
    constexpr Vector2 operator*(Vector2 p) const
    {
        return {a * p.x + b * p.y + origin.x,
                c * p.x + d * p.y + origin.y};
    }

    // Transform a direction (rotation and scale only, no translation).
    constexpr Vector2 applyBasis(Vector2 v) const
    {
        return {a * v.x + b * v.y,
                c * v.x + d * v.y};
    }

    // (P * L)(p) = P(L(p)): M = M_P M_L, origin = P(origin_L).
    constexpr Transform2D operator*(const Transform2D &L) const
    {
        return {a * L.a + b * L.c, a * L.b + b * L.d,
                c * L.a + d * L.c, c * L.b + d * L.d,
                (*this) * L.origin};
    }

    constexpr fx12 determinant() const { return a * d - b * c; }

    // Only a translation: no rotation, scale or flip.
    constexpr bool isTranslation() const { return a == 1 && b == 0 && c == 0 && d == 1; }

    // M^-1 = [d -b; -c a] / det;  origin' = -M^-1 origin.
    constexpr Transform2D inverse() const
    {
        fx12 det = determinant();
        DL_ASSERT(det != 0, "Transform2D::inverse of a singular matrix");
        Transform2D inv{d / det, -b / det,
                        -c / det, a / det,
                        {}};
        inv.origin = -inv.applyBasis(origin);
        return inv;
    }

    constexpr bool operator==(const Transform2D &) const = default;
};

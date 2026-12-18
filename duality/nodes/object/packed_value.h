// PackedValue: a property's value packed into three 32-bit parts, so the code that moves properties
// over time (tweens, keyframe animations) has one path for every type instead of a template each.
//
//     fx12, int, angle, enum, bool   a (fx12 as its raw value)
//     Vector2                        a, b (raw)
//     Vector3                        a, b, c (raw)
//     EulerAngles                    a, b, c (binary radians)
//     Color                          a = rgb15, b = alpha, c = boost (rgb15)
//
// The property itself is still set through the registry's setter, so side effects run as for a value
// set in code.

#pragma once

#include "duality/core/math/scalar/fixed.h"
#include "duality/nodes/object/registry.h"

#include <cstdint>

struct PackedValue
{
    int32_t a = 0, b = 0, c = 0;

    bool operator==(const PackedValue &) const = default;
};

// How a packed value moves between two keys. Bool and Enum don't blend: they change at the end.
enum class PackedKind : uint8_t
{
    Int,
    Fx12,
    Vector2,
    Color,
    Bool,
    Vector3,
    EulerAngles,
    Enum,
};

// The kind a property of type `type` packs as; false for a type that can't be animated (text,
// textures and other references).
bool packedKindOf(PropType type, PackedKind &kind);

// Through the registry's getter and setter. Only for types packedKindOf accepts.
PackedValue readPacked(const Node &node, const Property &property);
void writePacked(Node &node, const Property &property, const PackedValue &value);

// The value `e` of the way from `from` to `to` (fx12; 0 .. 1, a little outside for curves that
// overshoot). Rounded to nearest; colours channel by channel, clamped; Bool and Enum stay `from` until
// `e` reaches 1.
PackedValue blendPacked(PackedKind kind, const PackedValue &from, const PackedValue &to, fx12 e);

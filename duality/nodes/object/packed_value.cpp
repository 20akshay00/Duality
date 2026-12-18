#include "duality/nodes/object/packed_value.h"

#include <algorithm>
#include <initializer_list>

bool packedKindOf(PropType type, PackedKind &kind)
{
    switch (type)
    {
    case PropType::Int:
    case PropType::Angle: kind = PackedKind::Int; return true;
    case PropType::Fx12: kind = PackedKind::Fx12; return true;
    case PropType::Vector2: kind = PackedKind::Vector2; return true;
    case PropType::Color: kind = PackedKind::Color; return true;
    case PropType::Bool: kind = PackedKind::Bool; return true;
    case PropType::Vector3: kind = PackedKind::Vector3; return true;
    case PropType::EulerAngles: kind = PackedKind::EulerAngles; return true;
    case PropType::Enum: kind = PackedKind::Enum; return true;
    default: return false;
    }
}

PackedValue readPacked(const Node &node, const Property &p)
{
    switch (p.type)
    {
    case PropType::Int:
    case PropType::Angle:
    case PropType::Enum: { int32_t x = 0; p.get(node, &x); return {x}; }
    case PropType::Fx12: { fx12 x; p.get(node, &x); return {x.raw()}; }
    case PropType::Vector2: { Vector2 x; p.get(node, &x); return {x.x.raw(), x.y.raw()}; }
    case PropType::Color: { Color x; p.get(node, &x); return {x.value, x.alpha, x.boost}; }
    case PropType::Bool: { bool x = false; p.get(node, &x); return {x}; }
    case PropType::Vector3: { Vector3 x; p.get(node, &x); return {x.x.raw(), x.y.raw(), x.z.raw()}; }
    case PropType::EulerAngles: { EulerAngles x; p.get(node, &x); return {x.x, x.y, x.z}; }
    default: return {};
    }
}

void writePacked(Node &node, const Property &p, const PackedValue &v)
{
    switch (p.type)
    {
    case PropType::Int:
    case PropType::Angle:
    case PropType::Enum: { const int32_t x = v.a; p.set(node, &x); break; }
    case PropType::Fx12: { const fx12 x = fx12::fromRaw(v.a); p.set(node, &x); break; }
    case PropType::Vector2: { const Vector2 x{fx12::fromRaw(v.a), fx12::fromRaw(v.b)}; p.set(node, &x); break; }
    case PropType::Color: { const Color x(uint16_t(v.a), uint8_t(v.b), uint16_t(v.c)); p.set(node, &x); break; }
    case PropType::Bool: { const bool x = v.a != 0; p.set(node, &x); break; }
    case PropType::Vector3: { const Vector3 x{fx12::fromRaw(v.a), fx12::fromRaw(v.b), fx12::fromRaw(v.c)}; p.set(node, &x); break; }
    case PropType::EulerAngles: { const EulerAngles x{int(v.a), int(v.b), int(v.c)}; p.set(node, &x); break; }
    default: break;
    }
}

PackedValue blendPacked(PackedKind kind, const PackedValue &from, const PackedValue &to, fx12 e)
{
    // a + (b - a) * e, rounded to nearest (ints too: 0 -> 10 over 5 frames is 2, 4, 6, 8, 10)
    auto lerp = [e](int32_t a, int32_t b) { return a + int32_t(((int64_t(b) - a) * e.raw() + 2048) >> 12); };
    PackedValue v;
    switch (kind)
    {
    case PackedKind::Int:
    case PackedKind::Fx12:
        v.a = lerp(from.a, to.a);
        break;
    case PackedKind::Vector2:
        v.a = lerp(from.a, to.a);
        v.b = lerp(from.b, to.b);
        break;
    case PackedKind::Vector3:
    case PackedKind::EulerAngles:
        v.a = lerp(from.a, to.a);
        v.b = lerp(from.b, to.b);
        v.c = lerp(from.c, to.c);
        break;
    case PackedKind::Color:
        for (int shift : {0, 5, 10}) // rgb15: each 5-bit channel on its own; the boost (c) too
        {
            v.a |= std::clamp(int(lerp((from.a >> shift) & 31, (to.a >> shift) & 31)), 0, 31) << shift; // (int: int32_t is long on the ARM)
            v.c |= std::clamp(int(lerp((from.c >> shift) & 31, (to.c >> shift) & 31)), 0, 31) << shift;
        }
        v.b = std::clamp(int(lerp(from.b, to.b)), 0, 255); // the alpha
        break;
    case PackedKind::Bool:
    case PackedKind::Enum:
        v = e >= fx12(1) ? to : from;
        break;
    }
    return v;
}

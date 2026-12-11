#include "duality/pc_tools/node_values.h"

#include "duality/core/color.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/registry.h"

#include <cstdio>

namespace {

// Fixed point and binary radians as text: tooling on the PC, so doubles are fine here.
std::string number(fx12 v)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", v.raw() / 4096.0);
    return text;
}

std::string degrees(int32_t binaryRadians)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", binaryRadians * 360.0 / 32768.0);
    return text;
}

std::string valueText(const Node &node, const Property &p)
{
    switch (p.type)
    {
    case PropType::Int: { int32_t v = 0; p.get(node, &v); return std::to_string(v); }
    case PropType::Angle: { int32_t v = 0; p.get(node, &v); return degrees(v); }
    case PropType::Enum:
    {
        int32_t v = 0;
        p.get(node, &v);
        const EnumValue *named = p.enumInfo ? p.enumInfo->find(v) : nullptr;
        return named ? named->name : std::to_string(v);
    }
    case PropType::Bool: { bool v = false; p.get(node, &v); return v ? "true" : "false"; }
    case PropType::Fx12: { fx12 v; p.get(node, &v); return number(v); }
    case PropType::Vector2: { Vector2 v; p.get(node, &v); return "[" + number(v.x) + ", " + number(v.y) + "]"; }
    case PropType::Vector3:
    {
        Vector3 v;
        p.get(node, &v);
        return "[" + number(v.x) + ", " + number(v.y) + ", " + number(v.z) + "]";
    }
    case PropType::EulerAngles:
    {
        EulerAngles v;
        p.get(node, &v);
        return "[" + degrees(v.x) + ", " + degrees(v.y) + ", " + degrees(v.z) + "]";
    }
    case PropType::Color:
    {
        Color v;
        p.get(node, &v);
        const auto channel = [&](int shift) { return ((v.value >> shift) & 31) * 255 / 31; };
        char text[16];
        std::snprintf(text, sizeof text, "#%02x%02x%02x", channel(0), channel(5), channel(10));
        return text;
    }
    case PropType::String:
    case PropType::NodePath:
    {
        const char *v = nullptr;
        p.get(node, &v);
        return v ? std::string("\"") + v + "\"" : "none";
    }
    default: return std::string("(a ") + propTypeName(p.type) + ", not printable)";
    }
}

} // namespace

namespace node_values {

std::string describe(const Node &root, std::string_view request)
{
    const std::string text(request);
    const size_t colon = text.rfind(':');
    if (colon == std::string::npos)
        return text + ": not NODE:PROPERTY (Wizard:position)";
    const std::string path = text.substr(0, colon), property = text.substr(colon + 1);
    const Node *node = path == "." ? &root : root.findNode(path.c_str());
    if (!node)
        return text + ": no node '" + path + "' under " + root.name();
    const Property *p = node->type().findProperty(property.c_str());
    if (!p || !p->get)
        return text + ": a " + node->type().name + " has no property '" + property + "'";
    return text + " = " + valueText(*node, *p);
}

} // namespace node_values

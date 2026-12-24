#include "duality/nodes/lockstep/state_checksum.h"

#include "duality/core/color.h"
#include "duality/core/hash.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/random.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/object/registry.h"

namespace lockstep {

namespace {

// FNV-1a's step, one 32-bit word at a time instead of one byte: one multiply per word on the ARM9.
struct WordHasher
{
    uint32_t hash = 2166136261u;
    void add(uint32_t word) { hash = (hash ^ word) * 16777619u; }
    void add(fx12 value) { add(uint32_t(value.raw())); }
};

void addProperty(WordHasher &hasher, const Node &node, const Property &property)
{
    if (!property.get)
        return;
    switch (property.type)
    {
    case PropType::Int:
    case PropType::Angle:
    case PropType::Enum:
    {
        int32_t value = 0;
        property.get(node, &value);
        hasher.add(uint32_t(value));
        break;
    }
    case PropType::Bool:
    {
        bool value = false;
        property.get(node, &value);
        hasher.add(value ? 1u : 0u);
        break;
    }
    case PropType::Fx12:
    {
        fx12 value;
        property.get(node, &value);
        hasher.add(value);
        break;
    }
    case PropType::Vector2:
    {
        Vector2 value;
        property.get(node, &value);
        hasher.add(value.x);
        hasher.add(value.y);
        break;
    }
    case PropType::Vector3:
    {
        Vector3 value;
        property.get(node, &value);
        hasher.add(value.x);
        hasher.add(value.y);
        hasher.add(value.z);
        break;
    }
    case PropType::EulerAngles:
    {
        EulerAngles value;
        property.get(node, &value);
        hasher.add(uint32_t(value.x));
        hasher.add(uint32_t(value.y));
        hasher.add(uint32_t(value.z));
        break;
    }
    case PropType::Color:
    {
        Color value;
        property.get(node, &value);
        hasher.add(uint32_t(value.value) | uint32_t(value.alpha) << 16);
        break;
    }
    case PropType::PointList:
    {
        PointList value;
        property.get(node, &value);
        hasher.add(uint32_t(value.count));
        for (int i = 0; i < value.count; i++)
        {
            hasher.add(value.points[i].x);
            hasher.add(value.points[i].y);
        }
        break;
    }
    case PropType::Point3List:
    {
        Point3List value;
        property.get(node, &value);
        hasher.add(uint32_t(value.count));
        for (int i = 0; i < value.count; i++)
        {
            hasher.add(value.points[i].x);
            hasher.add(value.points[i].y);
            hasher.add(value.points[i].z);
        }
        break;
    }
    default: // a pointer: see the header
        break;
    }
}

constexpr uint32_t LOCAL_VIEW_ID = core::hashName(LOCAL_VIEW_GROUP);

void addNode(WordHasher &hasher, const Node &node)
{
    const TypeInfo &type = node.type();
    hasher.add(type.id);
    for (int depth = 0; depth <= type.depth; depth++)
    {
        const TypeInfo &level = *type.ancestors[depth];
        for (int i = 0; i < level.propertyCount; i++)
            addProperty(hasher, node, level.properties[i]);
    }
    uint32_t children = 0;
    for (Node &child : node.children())
    {
        if (child.isInGroup(LOCAL_VIEW_ID))
            continue; // not counted either: a console may show more or fewer local views
        addNode(hasher, child);
        children++;
    }
    hasher.add(children);
}

} // namespace

uint32_t stateChecksum(const Node &root, const Random &gameRandom)
{
    WordHasher hasher;
    addNode(hasher, root);
    const uint64_t random = gameRandom.state();
    hasher.add(uint32_t(random));
    hasher.add(uint32_t(random >> 32));
    return hasher.hash;
}

} // namespace lockstep

#include "editor/project/node_types/animatable_members.h"

#include "duality/nodes/object/packed_value.h"
#include "duality/nodes/object/registry.h"

std::vector<AnimatableMember> animatableMembers(const TypeCatalog &catalog, const std::string &nodeType)
{
    std::vector<AnimatableMember> out;
    for (const CatalogType *t : catalog.chain(nodeType))
    {
        const TypeInfo *info = registry::find(t->name.c_str());
        if (!info)
            continue; // a game type: the editor can't preview it
        for (int i = 0; i < info->propertyCount; i++)
        {
            PackedKind kind;
            if (packedKindOf(info->properties[i].type, kind))
                out.push_back({info->name, info->properties[i].name, false});
        }
        for (int i = 0; i < info->methodCount; i++)
            if (info->methods[i].call)
                out.push_back({info->name, info->methods[i].name, true});
    }
    return out;
}

std::string animatableType(const TypeCatalog &catalog, const std::string &nodeType, const std::string &property)
{
    for (const AnimatableMember &m : animatableMembers(catalog, nodeType))
        if (!m.method && m.name == property)
            return m.type;
    return "";
}

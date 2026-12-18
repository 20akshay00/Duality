#include "duality/nodes/object/registry.h"

#include "duality/core/assert.h"
#include "duality/render/textures/texture.h"

#include <cstring>

const char *propTypeName(PropType type)
{
    switch (type)
    {
    case PropType::Int:     return "int";
    case PropType::Bool:    return "bool";
    case PropType::Fx12:    return "fx12";
    case PropType::Vector2:    return "Vector2";
    case PropType::Angle:   return "angle";
    case PropType::Enum:    return "enum";
    case PropType::Texture: return "Texture";
    case PropType::NodePath: return "NodePath";
    case PropType::Scene:   return "Scene";
    case PropType::String:  return "String";
    case PropType::Color:   return "Color";
    case PropType::Font:    return "Font";
    case PropType::Sound:   return "Sound";
    case PropType::TileMap: return "TileMap";
    case PropType::PointList: return "PointList";
    case PropType::Vector3: return "Vector3";
    case PropType::EulerAngles: return "EulerAngles";
    case PropType::Mesh:    return "Mesh";
    case PropType::Material: return "Material";
    case PropType::CollisionMesh: return "CollisionMesh";
    case PropType::Point3List: return "Point3List";
    }
    return "?";
}

const EnumValue *EnumInfo::find(const char *valueName) const
{
    for (int i = 0; i < count; i++)
        if (std::strcmp(values[i].name, valueName) == 0)
            return &values[i];
    return nullptr;
}

const EnumValue *EnumInfo::find(int32_t value) const
{
    for (int i = 0; i < count; i++)
        if (values[i].value == value)
            return &values[i];
    return nullptr;
}

bool TypeInfo::inherits(const TypeInfo &other) const
{
    for (const TypeInfo *t = this; t; t = t->base)
        if (t == &other)
            return true;
    return false;
}

const Property *TypeInfo::findProperty(uint32_t propertyId) const
{
    for (const TypeInfo *t = this; t; t = t->base)
        for (int i = 0; i < t->propertyCount; i++)
            if (t->properties[i].id == propertyId)
                return &t->properties[i];
    return nullptr;
}

const Property *TypeInfo::findProperty(const char *propertyName) const
{
    return findProperty(core::hashName(propertyName));
}

const SignalInfo *TypeInfo::findSignal(uint32_t signalId) const
{
    for (const TypeInfo *t = this; t; t = t->base)
        for (int i = 0; i < t->signalCount; i++)
            if (t->signals[i].id == signalId)
                return &t->signals[i];
    return nullptr;
}

const MethodInfo *TypeInfo::findMethod(uint32_t methodId) const
{
    for (const TypeInfo *t = this; t; t = t->base)
        for (int i = 0; i < t->methodCount; i++)
            if (t->methods[i].id == methodId)
                return &t->methods[i];
    return nullptr;
}

namespace registry {

namespace {
// constinit: guaranteed to be initialised (to nullptr) at compile time, so it
// is valid before ANY static constructor runs, whichever file's runs first.
constinit const Registrar *head = nullptr;
constinit int typeCount = 0;
} // namespace

Registrar::Registrar(const TypeInfo &t) : type(&t), next(head)
{
    head = this;
    typeCount++;
}

const Registrar *first() { return head; }
int count() { return typeCount; }

const TypeInfo *find(uint32_t id)
{
    for (const Registrar *r = head; r; r = r->next)
        if (r->type->id == id)
            return r->type;
    return nullptr;
}

const TypeInfo *find(const char *name)
{
    return find(core::hashName(name));
}

void verify()
{
    for (const Registrar *a = head; a; a = a->next)
    {
        const TypeInfo &type = *a->type;
        for (const Registrar *b = a->next; b; b = b->next)
            DL_ASSERT(type.id != b->type->id, "registry: types '%s' and '%s' have the same ID %08lx",
                      type.name, b->type->name, (unsigned long)type.id);

        // Every property visible on this type (own and inherited) needs a distinct ID,
        // or findProperty() would silently pick one of them.
        for (const TypeInfo *t = &type; t; t = t->base)
            for (int i = 0; i < t->propertyCount; i++)
                for (const TypeInfo *u = t; u; u = u->base)
                    for (int j = (u == t ? i + 1 : 0); j < u->propertyCount; j++)
                        DL_ASSERT(t->properties[i].id != u->properties[j].id,
                                  "registry: %s has two properties with ID %08lx ('%s' in %s, '%s' in %s)",
                                  type.name, (unsigned long)t->properties[i].id,
                                  t->properties[i].name, t->name, u->properties[j].name, u->name);

        // Likewise signals and methods (a signal and a method may share a name).
        for (const TypeInfo *t = &type; t; t = t->base)
            for (int i = 0; i < t->signalCount; i++)
                DL_ASSERT(type.findSignal(t->signals[i].id) == &t->signals[i],
                          "registry: %s has two signals with ID %08lx ('%s' in %s)", type.name,
                          (unsigned long)t->signals[i].id, t->signals[i].name, t->name);
        for (const TypeInfo *t = &type; t; t = t->base)
            for (int i = 0; i < t->methodCount; i++)
                DL_ASSERT(type.findMethod(t->methods[i].id) == &t->methods[i],
                          "registry: %s has two methods with ID %08lx ('%s' in %s)", type.name,
                          (unsigned long)t->methods[i].id, t->methods[i].name, t->name);
    }

    // Scene files name textures too.
    for (const Texture *a = Texture::first(); a; a = a->next())
        for (const Texture *b = a->next(); b; b = b->next())
            DL_ASSERT(a->id() != b->id(), "registry: textures '%s' and '%s' have the same ID %08lx",
                      a->name(), b->name(), (unsigned long)a->id());
}

} // namespace registry

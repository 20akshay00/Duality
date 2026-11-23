// The type registry: run-time information about node classes.
//
// C++ has no reflection, but scenes are data: the loader receives "Sprite2D"
// and must construct one, then set its "position". So every node class
// registers a TypeInfo: its name, base class, size, how to construct it, and
// its properties (fields the scene file / editor may set). The loader, the PC
// converter and (later) the editor all read the same table.
// Walkthrough: docs/scenes.html.
//
// Declaring a node type takes two lines:
//
//     // bow.h
//     class Bow : public Node2D
//     {
//         DL_NODE(Bow, Node2D)       // first in the class; adds TYPE and type()
//     public:
//         int arrows = 10;
//         void setDraw(fx12 d);  fx12 draw() const;
//     };
//
//     // bow.cpp
//     DL_TYPE(Bow,
//         DL_FIELD(arrows),                // a member variable
//         DL_ACCESSOR(draw, draw, setDraw)) // through a getter and a setter
//
// A property's type is deduced from the member (or the getter's return type):
//     int -> Int, bool -> Bool, fx12 -> Fx12, Vec2 -> Vec2, Texture* -> Texture,
//     const SceneData* -> Scene, an enum with DL_ENUM -> Enum.  DL_ANGLE(member) marks an int as an angle.
// Setters run their side effects (Sprite2D::setTexture acquires VRAM), so a
// property set by the loader behaves exactly like one set by code.
//
// Rules: DL_TYPE goes in exactly one .cpp, in the same namespace as the class
// (normally the global one). The class must be default-constructible. A
// subclass that isn't registered still works; it just reports its nearest
// registered ancestor's type and can't be named in scene files.

#pragma once

#include "duality/core/hash.h"
#include "duality/core/math/vec2.h"

#include <cstdint>
#include <new> // placement new
#include <type_traits>

class Node;
class Texture;
struct SceneData;

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

enum class PropType : uint8_t
{
    Int,
    Bool,
    Fx12,
    Vec2,
    Angle,   // an int in binary radians (32768 = one turn); scene files write degrees
    Enum,
    Texture,  // a Texture*, written by texture name in scene files
    NodePath, // a NodeRef<T> member: a path, resolved to a node before ready()
    Scene,    // a const SceneData*, written by scene name in scene files (to instance it)
};

// The part of NodeRef<T> (node_ref.h) the registry needs: the path it stores.
class NodeRefBase
{
public:
    const char *path() const { return path_; }
    void setPath(const char *path) { path_ = path; node_ = nullptr; } // not copied, like names

protected:
    const char *path_ = nullptr;
    Node *node_ = nullptr;
};

const char *propTypeName(PropType type);

// The named values of an enum, for scene files and the editor (see DL_ENUM).
struct EnumValue
{
    const char *name;
    int32_t value;
};

struct EnumInfo
{
    const char *name;
    const EnumValue *values;
    int count;

    const EnumValue *find(const char *valueName) const; // nullptr if unknown
    const EnumValue *find(int32_t value) const;
};

// One property. Values cross this interface as a fixed C++ type per PropType:
//     Int, Angle, Enum: int32_t    Bool: bool    Fx12: fx12    Vec2: Vec2
//     Texture: Texture*            NodePath: const char* (the path)
//     Scene: const SceneData*
// `set` receives a pointer to such a value; `get` writes one to `out`.
struct Property
{
    const char *name = nullptr; // nullptr marks the end of a property list
    uint32_t id = 0;            // core::hashName(name)
    PropType type = PropType::Int;
    const EnumInfo *enumInfo = nullptr; // for PropType::Enum
    void (*set)(Node &node, const void *value) = nullptr;
    void (*get)(const Node &node, void *out) = nullptr;
    void (*resolve)(Node &node) = nullptr; // NodePath: look the path up (panics if missing)
};

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

struct TypeInfo
{
    const char *name;
    uint32_t id;          // core::hashName(name)
    const TypeInfo *base; // nullptr for Node
    uint32_t size;        // sizeof on this platform (DS and PC differ)
    uint32_t align;
    Node *(*construct)(void *memory); // placement-new a default-constructed node
    const Property *properties;       // this class's own properties
    int propertyCount;

    // Is this type `other` or derived from it? Walks the base chain.
    bool inherits(const TypeInfo &other) const;

    // Own and inherited properties; nullptr if there's none of that name.
    const Property *findProperty(uint32_t id) const;
    const Property *findProperty(const char *name) const;
};

namespace registry {

// Each DL_TYPE creates one Registrar, a static object whose constructor links
// it into a list before main() runs (the same trick as the tests' TEST()).
struct Registrar
{
    const TypeInfo *type;
    const Registrar *next;
    explicit Registrar(const TypeInfo &type);
};

const Registrar *first(); // walk with ->next; the order is unspecified
int count();

const TypeInfo *find(uint32_t id); // nullptr if unknown
const TypeInfo *find(const char *name);

// Panics if two types share a name or ID, or if two properties visible on one
// type share an ID. Called at start-up (app::run) and by the tests.
void verify();

} // namespace registry

// ---------------------------------------------------------------------------
// Machinery behind the macros
// ---------------------------------------------------------------------------

namespace registry::detail {

template <class>
inline constexpr bool alwaysFalse = false; // for static_assert inside if constexpr

// Which PropType a C++ type maps to.
template <class V>
constexpr PropType propTypeOf()
{
    if constexpr (std::is_base_of_v<NodeRefBase, V>)
        return PropType::NodePath;
    else if constexpr (std::is_same_v<V, bool>)
        return PropType::Bool;
    else if constexpr (std::is_enum_v<V>)
        return PropType::Enum;
    else if constexpr (std::is_integral_v<V>)
        return PropType::Int;
    else if constexpr (std::is_same_v<V, fx12>)
        return PropType::Fx12;
    else if constexpr (std::is_same_v<V, Vec2>)
        return PropType::Vec2;
    else if constexpr (std::is_same_v<V, Texture *>)
        return PropType::Texture;
    else if constexpr (std::is_same_v<V, const SceneData *>)
        return PropType::Scene;
    else
        static_assert(alwaysFalse<V>, "this member type can't be a property (yet)");
}

// Convert between the member's type V and the interface type (see Property).
template <class V>
void store(V &target, const void *value)
{
    if constexpr (std::is_base_of_v<NodeRefBase, V>)
        target.setPath(*static_cast<const char *const *>(value));
    else if constexpr (std::is_same_v<V, bool>)
        target = *static_cast<const bool *>(value);
    else if constexpr (std::is_enum_v<V> || std::is_integral_v<V>)
        target = V(*static_cast<const int32_t *>(value));
    else
        target = *static_cast<const V *>(value);
}

template <class V>
void load(const V &source, void *out)
{
    if constexpr (std::is_base_of_v<NodeRefBase, V>)
        *static_cast<const char **>(out) = source.path();
    else if constexpr (std::is_same_v<V, bool>)
        *static_cast<bool *>(out) = source;
    else if constexpr (std::is_enum_v<V> || std::is_integral_v<V>)
        *static_cast<int32_t *>(out) = int32_t(source);
    else
        *static_cast<V *>(out) = source;
}

// A pointer to member (`&Bow::arrows`) as a template argument: the compiler
// generates one small set/get function per property.
template <class T, auto Member>
using FieldType = std::remove_cvref_t<decltype(std::declval<T &>().*Member)>;

template <class T, auto Member>
void setField(Node &node, const void *value) { store(static_cast<T &>(node).*Member, value); }

template <class T, auto Member>
void getField(const Node &node, void *out) { load(static_cast<const T &>(node).*Member, out); }

template <class T, auto Getter>
using AccessorType = std::remove_cvref_t<decltype((std::declval<const T &>().*Getter)())>;

template <class T, auto Getter, auto Setter>
void setAccessor(Node &node, const void *value)
{
    AccessorType<T, Getter> v{};
    store(v, value);
    (static_cast<T &>(node).*Setter)(v);
}

template <class T, auto Getter>
void getAccessor(const Node &node, void *out) { load((static_cast<const T &>(node).*Getter)(), out); }

template <class V>
constexpr Property makeProperty(const char *name, PropType type)
{
    Property p;
    p.name = name;
    p.id = core::hashName(name);
    p.type = type;
    if constexpr (std::is_enum_v<V>)
        p.enumInfo = dlEnumInfo(V{}); // declared by DL_ENUM; found by argument-dependent lookup
    return p;
}

// NodeRef<T>::resolve needs Node's full definition; it's only instantiated in
// .cpp files with DL_TYPE, which include node_ref.h.
template <class T, auto Member>
void resolveField(Node &node) { (static_cast<T &>(node).*Member).resolve(node); }

template <class T, auto Member>
constexpr Property field(const char *name)
{
    using V = FieldType<T, Member>;
    Property p = makeProperty<V>(name, propTypeOf<V>());
    p.set = &setField<T, Member>;
    p.get = &getField<T, Member>;
    if constexpr (std::is_base_of_v<NodeRefBase, V>)
        p.resolve = &resolveField<T, Member>;
    return p;
}

template <class T, auto Member>
constexpr Property angleField(const char *name)
{
    static_assert(std::is_integral_v<FieldType<T, Member>>, "DL_ANGLE needs an integer member");
    Property p = field<T, Member>(name);
    p.type = PropType::Angle;
    return p;
}

template <class T, auto Getter, auto Setter>
constexpr Property accessor(const char *name)
{
    using V = AccessorType<T, Getter>;
    Property p = makeProperty<V>(name, propTypeOf<V>());
    p.set = &setAccessor<T, Getter, Setter>;
    p.get = &getAccessor<T, Getter>;
    return p;
}

template <class T>
Node *constructAt(void *memory) { return new (memory) T; }

template <class T>
constexpr TypeInfo makeType(const char *name, const Property *properties, int count)
{
    const TypeInfo *base = nullptr;
    if constexpr (!std::is_same_v<T, Node>)
        base = &T::BaseClass::TYPE;
    Node *(*construct)(void *) = nullptr;
    if constexpr (std::is_default_constructible_v<T> && !std::is_abstract_v<T>)
        construct = &constructAt<T>;
    return TypeInfo{name, core::hashName(name), base, uint32_t(sizeof(T)), uint32_t(alignof(T)),
                    construct, properties, count};
}

} // namespace registry::detail

// ---------------------------------------------------------------------------
// The macros
// ---------------------------------------------------------------------------

// Inside the class, first. Leaves the access at `private:`.
#define DL_NODE(Class, Base)                                           \
public:                                                                \
    using BaseClass = Base;                                            \
    static const ::TypeInfo TYPE;                                      \
    const ::TypeInfo &type() const override { return TYPE; }           \
                                                                       \
private:                                                               \
    friend struct DlTypeDef_##Class; /* DL_TYPE may name private members */

// In the class's .cpp. The list may be empty: DL_TYPE(Node2D).
// The trailing Property{} ends the list (and keeps the array non-empty).
#define DL_TYPE(Class, ...)                                                               \
    struct DlTypeDef_##Class                                                              \
    {                                                                                     \
        using Self = Class;                                                               \
        static constexpr ::Property properties[] = {__VA_ARGS__ __VA_OPT__(, )::Property{}}; \
        static constexpr int count = int(sizeof(properties) / sizeof(properties[0])) - 1; \
    };                                                                                    \
    const ::TypeInfo Class::TYPE =                                                        \
        ::registry::detail::makeType<Class>(#Class, DlTypeDef_##Class::properties,        \
                                            DlTypeDef_##Class::count);                    \
    static ::registry::Registrar dlRegistrar_##Class{Class::TYPE}

#define DL_FIELD(member) ::registry::detail::field<Self, &Self::member>(#member)
#define DL_ANGLE(member) ::registry::detail::angleField<Self, &Self::member>(#member)
#define DL_ACCESSOR(name, getter, setter) \
    ::registry::detail::accessor<Self, &Self::getter, &Self::setter>(#name)

// Named enum values, after the enum's definition (in a header):
//     DL_ENUM(Screens, DL_ENUM_VALUE(Screens, Top), DL_ENUM_VALUE(Screens, Bottom))
#define DL_ENUM_VALUE(Enum, value) ::EnumValue{#value, int32_t(Enum::value)}
#define DL_ENUM(Enum, ...)                                                          \
    inline constexpr ::EnumValue dlEnumValues_##Enum[] = {__VA_ARGS__};             \
    inline constexpr ::EnumInfo dlEnumInfo_##Enum{                                  \
        #Enum, dlEnumValues_##Enum,                                                 \
        int(sizeof(dlEnumValues_##Enum) / sizeof(dlEnumValues_##Enum[0]))};        \
    constexpr const ::EnumInfo *dlEnumInfo(Enum) { return &dlEnumInfo_##Enum; }

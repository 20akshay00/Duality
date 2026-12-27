// The type registry: run-time information about node classes.
//
// C++ has no reflection, but scenes are data: the loader receives "Sprite2D"
// and must construct one, then set its "position". So every node class
// registers a TypeInfo: its name, base class, size, how to construct it, and
// its properties (fields the scene file / editor may set). The loader, the PC
// converter and (later) the editor all read the same table.
// Walkthrough: docs/learning/scenes.html.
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
// Signals and handler methods are listed the same way, so scene files can
// connect them (signal.h):
//
//     DL_TYPE(Fruit, DL_FIELD(speed), DL_SIGNAL(caught), DL_METHOD(onTouch))
//
// DL_SIGNAL(member) names a Signal<...> member; DL_METHOD(name) a member function
// returning void. The macros may appear in any order; DL_TYPE sorts them into
// the type's property, signal and method tables at compile time.
//
// A property's type is deduced from the member (or the getter's return type):
//     int -> Int, bool -> Bool, fx12 -> Fx12, Vector2 -> Vector2, Texture* -> Texture,
//     const SceneData* -> Scene, an enum with DL_ENUM -> Enum, const char* -> String,
//     Color -> Color, const Font* -> Font, const SoundEntry* -> Sound, PointList -> PointList
//     (accessors only: the setter copies the points), Vector3 -> Vector3,
//     EulerAngles -> EulerAngles, const Mesh* -> Mesh, StandardMaterial3D* -> Material,
//     Point3List -> Point3List (accessors only, as PointList).  DL_ANGLE(member) marks an int as an angle.
//     A type naming a PropertyValue (StateMachine, core/state_machine.h) is a property of that type.
// Setters run their side effects (Sprite2D::setTexture acquires VRAM), so a
// property set by the loader behaves exactly like one set by code.
//
// Rules: DL_TYPE goes in exactly one .cpp, in the same namespace as the class
// (normally the global one). The class must be default-constructible. A
// subclass that isn't registered still works; it just reports its nearest
// registered ancestor's type and can't be named in scene files.

#pragma once

#include "duality/core/color.h"
#include "duality/core/hash.h"
#include "duality/core/math/linalg/euler_angles.h"
#include "duality/core/math/linalg/vector2.h"
#include "duality/core/math/linalg/vector3.h"
#include "duality/core/state_machine.h" // scripts use StateMachine without an include
#include "duality/nodes/object/signal.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <new> // placement new
#include <type_traits>

class Node;
class Texture;
class Font;
class TileMapData;
struct SceneData;
struct SoundEntry;
struct Mesh;
struct StandardMaterial3D;
struct CollisionMesh;

// ---------------------------------------------------------------------------
// Properties
// ---------------------------------------------------------------------------

enum class PropType : uint8_t
{
    Int,
    Bool,
    Fx12,
    Vector2,
    Angle,   // an int in binary radians (32768 = one turn); scene files write degrees
    Enum,
    Texture,  // a Texture*, written by texture name in scene files
    NodePath, // a NodeRef<T> member: a path, resolved to a node before ready()
    Scene,    // a const SceneData*, written by scene name in scene files (to instance it)
    String,   // a const char*: text, kept in the scene's string table
    Color,    // a Color (rgb15), written "#rrggbb" in scene files
    Font,     // a const Font*, written by font name in scene files
    Sound,    // a const SoundEntry* (duality/audio/audio.h), written by sound name in scene files
    TileMap,  // a const TileMapData* (render/2d/tile_map_data.h), written by name ("level1/Ground")
    PointList, // up to MAX_PROPERTY_POINTS points, through a getter / setter taking a PointList
               // (core/math/linalg/vector2.h); written [[x, y], ...] in scene files
    Vector3,     // a Vector3, written [x, y, z] in scene files
    EulerAngles, // an EulerAngles (binary radians per axis); scene files write degrees [x, y, z]
    Mesh,        // a const Mesh* (render/3d/mesh.h), written by mesh name ("BoxMesh")
    Material,    // a StandardMaterial3D* (render/3d/standard_material_3d.h), written by material name
    CollisionMesh, // a const CollisionMesh* (core/math/geometry/collision_mesh.h), written by name
    Point3List,    // up to MAX_PROPERTY_POINTS_3D points, through a getter / setter taking a Point3List
                   // (core/math/linalg/vector3.h); written [[x, y, z], ...] in scene files
};

// The most points a PointList property holds (the scene format's size byte: 1 + 8 per point).
constexpr int MAX_PROPERTY_POINTS = 31;
// The most points a Point3List property holds (1 + 12 per point in the size byte).
constexpr int MAX_PROPERTY_POINTS_3D = 21;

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
//     Int, Angle, Enum: int32_t    Bool: bool    Fx12: fx12    Vector2: Vector2
//     Texture: Texture*            NodePath: const char* (the path)
//     Scene: const SceneData*      String: const char*     Color: Color
//     Font: const Font*            Sound: const SoundEntry*      TileMap: const TileMapData*
//     PointList: PointList (valid only during the call: a setter copies the points)
//     Vector3: Vector3             EulerAngles: EulerAngles      Mesh: const Mesh*
//     Material: StandardMaterial3D*  CollisionMesh: const CollisionMesh*
//     Point3List: Point3List (valid only during the call, as PointList)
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

// A signal a scene file may connect: how to find it on a node, and its argument types.
struct SignalInfo
{
    const char *name = nullptr;
    uint32_t id = 0;
    const SignatureInfo *signature = nullptr; // compare by address
    SignalBase &(*get)(Node &node) = nullptr;
};

// A method a scene file may connect a signal to.
struct MethodInfo
{
    const char *name = nullptr;
    uint32_t id = 0;
    const SignatureInfo *signature = nullptr;
    // Connects `signal` to this method on `target`. Only valid when the signal's
    // signature is this method's (the loader and converter check first).
    void (*connect)(SignalBase &signal, Node &target) = nullptr;
    // Calls it on `target`; only for a method without arguments (nullptr otherwise). Keyframe
    // animations' method keys use it.
    void (*call)(Node &target) = nullptr;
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
    const SignalInfo *signals;        // this class's own signals
    int signalCount;
    const MethodInfo *methods;        // this class's own connectable methods
    int methodCount;
    // The chain from Node down: ancestors[0] is Node's, ancestors[depth] this one. Node::is<T>() reads
    // one entry instead of walking `base` (the renderers ask several times per node per frame).
    const TypeInfo *const *ancestors;
    int depth;
    // Which of the node types a renderer handles this one is, as bits of the renderer's own (nodes/servers/);
    // 0 until a node of it is first drawn. A walk then reads one word for each node instead of asking a dozen
    // type questions, nearly all of them answered no.
    mutable uint16_t drawnKinds2D = 0, drawnKinds3D = 0;

    // Is this type `other` or derived from it?
    bool inherits(const TypeInfo &other) const { return depth >= other.depth && ancestors[other.depth] == &other; }

    // Own and inherited properties; nullptr if there's none of that name.
    const Property *findProperty(uint32_t id) const;
    const Property *findProperty(const char *name) const;
    // Own and inherited signals and methods, likewise.
    const SignalInfo *findSignal(uint32_t id) const;
    const MethodInfo *findMethod(uint32_t id) const;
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

// A member that stands for a value of another type (a StateMachine is its State enum): it names
// the type as PropertyValue and reads and writes it through propertyValue() / setPropertyValue().
template <class V>
concept ValueStandIn = requires(V &v, const V &c) {
    typename V::PropertyValue;
    v.setPropertyValue(c.propertyValue());
};

// Which PropType a C++ type maps to (propTypeOf), and whether there is one (canBeProperty).
template <class V>
constexpr PropType propTypeOf();

template <class V>
constexpr bool canBeProperty()
{
    if constexpr (ValueStandIn<V>)
        return canBeProperty<typename V::PropertyValue>();
    else if constexpr (std::is_enum_v<V>)
        return requires { dlEnumInfo(V{}); }; // only enums with DL_ENUM names
    else
        return std::is_base_of_v<NodeRefBase, V> || std::is_integral_v<V> || std::is_same_v<V, fx12> ||
               std::is_same_v<V, Vector2> || std::is_same_v<V, Texture *> || std::is_same_v<V, const SceneData *> ||
               std::is_same_v<V, const char *> || std::is_same_v<V, Color> || std::is_same_v<V, const Font *> ||
               std::is_same_v<V, const SoundEntry *> || std::is_same_v<V, const TileMapData *> ||
               std::is_same_v<V, PointList> || std::is_same_v<V, Vector3> || std::is_same_v<V, EulerAngles> ||
               std::is_same_v<V, const Mesh *> || std::is_same_v<V, StandardMaterial3D *> ||
               std::is_same_v<V, const CollisionMesh *> || std::is_same_v<V, Point3List>;
}

template <class V>
constexpr PropType propTypeOf()
{
    if constexpr (ValueStandIn<V>)
        return propTypeOf<typename V::PropertyValue>();
    else if constexpr (std::is_base_of_v<NodeRefBase, V>)
        return PropType::NodePath;
    else if constexpr (std::is_same_v<V, bool>)
        return PropType::Bool;
    else if constexpr (std::is_enum_v<V>)
        return PropType::Enum;
    else if constexpr (std::is_integral_v<V>)
        return PropType::Int;
    else if constexpr (std::is_same_v<V, fx12>)
        return PropType::Fx12;
    else if constexpr (std::is_same_v<V, Vector2>)
        return PropType::Vector2;
    else if constexpr (std::is_same_v<V, Texture *>)
        return PropType::Texture;
    else if constexpr (std::is_same_v<V, const SceneData *>)
        return PropType::Scene;
    else if constexpr (std::is_same_v<V, const char *>)
        return PropType::String;
    else if constexpr (std::is_same_v<V, Color>)
        return PropType::Color;
    else if constexpr (std::is_same_v<V, const Font *>)
        return PropType::Font;
    else if constexpr (std::is_same_v<V, const SoundEntry *>)
        return PropType::Sound;
    else if constexpr (std::is_same_v<V, const TileMapData *>)
        return PropType::TileMap;
    else if constexpr (std::is_same_v<V, PointList>)
        return PropType::PointList;
    else if constexpr (std::is_same_v<V, Point3List>)
        return PropType::Point3List;
    else if constexpr (std::is_same_v<V, Vector3>)
        return PropType::Vector3;
    else if constexpr (std::is_same_v<V, EulerAngles>)
        return PropType::EulerAngles;
    else if constexpr (std::is_same_v<V, const Mesh *>)
        return PropType::Mesh;
    else if constexpr (std::is_same_v<V, StandardMaterial3D *>)
        return PropType::Material;
    else if constexpr (std::is_same_v<V, const CollisionMesh *>)
        return PropType::CollisionMesh;
    else
        static_assert(alwaysFalse<V>, "this member type can't be a property (yet)");
}

// Convert between the member's type V and the interface type (see Property).
template <class V>
void store(V &target, const void *value)
{
    if constexpr (ValueStandIn<V>)
    {
        typename V::PropertyValue v{};
        store(v, value);
        target.setPropertyValue(v);
    }
    else if constexpr (std::is_base_of_v<NodeRefBase, V>)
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
    if constexpr (ValueStandIn<V>)
        load(source.propertyValue(), out);
    else if constexpr (std::is_base_of_v<NodeRefBase, V>)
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
    if constexpr (ValueStandIn<V>)
        p.enumInfo = makeProperty<typename V::PropertyValue>(name, type).enumInfo;
    else if constexpr (std::is_enum_v<V>)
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

// --- Signals and methods ---

template <class T, auto Member>
SignalBase &getSignal(Node &node) { return static_cast<T &>(node).*Member; }

template <class T, auto Member>
constexpr SignalInfo signal(const char *name)
{
    using S = FieldType<T, Member>;
    static_assert(std::is_base_of_v<SignalBase, S>, "DL_SIGNAL needs a Signal<...> member");
    return SignalInfo{name, core::hashName(name), S::SIGNATURE, &getSignal<T, Member>};
}

// The argument types of a method pointer `void (C::*)(Args...)`.
template <class M>
struct MethodTraits
{
    static_assert(alwaysFalse<M>, "DL_METHOD needs a non-overloaded member function returning void");
};
template <class C, class... Args>
struct MethodTraits<void (C::*)(Args...)>
{
    using SignalType = Signal<Args...>;
};

template <class T, auto Method>
void connectMethod(SignalBase &signal, Node &target)
{
    using S = typename MethodTraits<decltype(Method)>::SignalType;
    static_cast<S &>(signal).template connect<Method>(static_cast<T *>(&target));
}

template <class T, auto Method>
void callMethod(Node &target)
{
    (static_cast<T &>(target).*Method)();
}

template <class T, auto Method>
constexpr MethodInfo method(const char *name)
{
    using S = typename MethodTraits<decltype(Method)>::SignalType;
    void (*call)(Node &) = nullptr;
    if constexpr (std::is_same_v<S, Signal<>>)
        call = &callMethod<T, Method>;
    return MethodInfo{name, core::hashName(name), S::SIGNATURE, &connectMethod<T, Method>, call};
}

// --- DL_TYPE's list: properties, signals and methods in any order ---
//
// Each DL_FIELD / DL_SIGNAL / DL_METHOD converts to a Member; DL_TYPE counts
// each kind and copies them into three arrays, all at compile time.

struct Member
{
    enum class Kind : uint8_t { End, Property, Signal, Method };
    Kind kind = Kind::End;
    Property property;
    SignalInfo signal;
    MethodInfo method;

    constexpr Member() = default;
    constexpr Member(const Property &p) : kind(Kind::Property), property(p) {}
    constexpr Member(const SignalInfo &s) : kind(Kind::Signal), signal(s) {}
    constexpr Member(const MethodInfo &m) : kind(Kind::Method), method(m) {}
};

template <size_t N>
constexpr int countOf(const Member (&members)[N], Member::Kind kind)
{
    int n = 0;
    for (const Member &m : members)
        n += m.kind == kind;
    return n;
}

// The members of one kind, plus a default (empty) entry at the end, which also
// keeps the array from having size zero.
template <class Out, int Count, size_t N>
constexpr std::array<Out, Count + 1> pick(const Member (&members)[N])
{
    std::array<Out, Count + 1> out{};
    int next = 0;
    for (const Member &m : members)
    {
        if constexpr (std::is_same_v<Out, Property>)
        {
            if (m.kind == Member::Kind::Property)
                out[next++] = m.property;
        }
        else if constexpr (std::is_same_v<Out, SignalInfo>)
        {
            if (m.kind == Member::Kind::Signal)
                out[next++] = m.signal;
        }
        else
        {
            if (m.kind == Member::Kind::Method)
                out[next++] = m.method;
        }
    }
    return out;
}

// --- The lists dlscript writes for a script (a game class in one header) ---
//
// dlscript lists every public field, getter / setter pair and void method of a script, but
// not all are what the editor can show or connect: those become an empty Member, which
// DL_TYPE skips (as Unity skips public fields it can't serialize).

template <class T, auto MemberPtr>
constexpr Member autoField(const char *name)
{
    // (A const member can't be set: not a property.)
    using Declared = std::remove_reference_t<decltype(std::declval<T &>().*MemberPtr)>;
    if constexpr (canBeProperty<FieldType<T, MemberPtr>>() && !std::is_const_v<Declared>)
        return field<T, MemberPtr>(name);
    else
        return Member{};
}

template <class T, auto Getter, auto Setter>
constexpr Member autoAccessor(const char *name)
{
    if constexpr (canBeProperty<AccessorType<T, Getter>>())
        return accessor<T, Getter, Setter>(name);
    else
        return Member{};
}

template <class T>
Node *constructAt(void *memory) { return new (memory) T; }

// How many registered bases a type has (Node: 0), and the chain of their TypeInfos (TypeInfo::ancestors).
template <class T>
constexpr int typeDepth()
{
    if constexpr (std::is_same_v<T, Node>)
        return 0;
    else
        return typeDepth<typename T::BaseClass>() + 1;
}

template <class T>
constexpr std::array<const TypeInfo *, typeDepth<T>() + 1> makeAncestors()
{
    std::array<const TypeInfo *, typeDepth<T>() + 1> chain{};
    if constexpr (!std::is_same_v<T, Node>)
    {
        const auto above = makeAncestors<typename T::BaseClass>();
        for (size_t i = 0; i < above.size(); i++)
            chain[i] = above[i];
    }
    chain[typeDepth<T>()] = &T::TYPE;
    return chain;
}

template <class T>
inline constexpr auto ancestorsOf = makeAncestors<T>();

template <class T>
constexpr TypeInfo makeType(const char *name, const Property *properties, int count, const SignalInfo *signals,
                            int signalCount, const MethodInfo *methods, int methodCount)
{
    const TypeInfo *base = nullptr;
    if constexpr (!std::is_same_v<T, Node>)
        base = &T::BaseClass::TYPE;
    Node *(*construct)(void *) = nullptr;
    if constexpr (std::is_default_constructible_v<T> && !std::is_abstract_v<T>)
        construct = &constructAt<T>;
    return TypeInfo{name, core::hashName(name), base, uint32_t(sizeof(T)), uint32_t(alignof(T)),
                    construct, properties, count, signals, signalCount, methods, methodCount,
                    ancestorsOf<T>.data(), typeDepth<T>()};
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
    friend struct DlTypeDef_##Class; /* DL_TYPE may name private members */ \
    friend struct DlStateTables_##Class; /* so may StateMachine tables */

// In the class's .cpp. The list may be empty: DL_TYPE(Node2D).
// The trailing Member{} keeps the array non-empty.
#define DL_TYPE(Class, ...)                                                                          \
    struct DlTypeDef_##Class                                                                         \
    {                                                                                                \
        using Self = Class;                                                                          \
        using Member = ::registry::detail::Member;                                                   \
        static constexpr Member members[] = {__VA_ARGS__ __VA_OPT__(, ) Member{}};                   \
        static constexpr int propertyCount = ::registry::detail::countOf(members, Member::Kind::Property); \
        static constexpr int signalCount = ::registry::detail::countOf(members, Member::Kind::Signal);     \
        static constexpr int methodCount = ::registry::detail::countOf(members, Member::Kind::Method);     \
        static constexpr auto properties = ::registry::detail::pick<::Property, propertyCount>(members);   \
        static constexpr auto signals = ::registry::detail::pick<::SignalInfo, signalCount>(members);      \
        static constexpr auto methods = ::registry::detail::pick<::MethodInfo, methodCount>(members);      \
    };                                                                                               \
    const ::TypeInfo Class::TYPE = ::registry::detail::makeType<Class>(                              \
        #Class, DlTypeDef_##Class::properties.data(), DlTypeDef_##Class::propertyCount,              \
        DlTypeDef_##Class::signals.data(), DlTypeDef_##Class::signalCount,                           \
        DlTypeDef_##Class::methods.data(), DlTypeDef_##Class::methodCount);                          \
    static ::registry::Registrar dlRegistrar_##Class{Class::TYPE}

#define DL_FIELD(member) ::registry::detail::field<Self, &Self::member>(#member)
#define DL_ANGLE(member) ::registry::detail::angleField<Self, &Self::member>(#member)
#define DL_ACCESSOR(name, getter, setter) \
    ::registry::detail::accessor<Self, &Self::getter, &Self::setter>(#name)
#define DL_SIGNAL(member) ::registry::detail::signal<Self, &Self::member>(#member)
#define DL_METHOD(name) ::registry::detail::method<Self, &Self::name>(#name)
// Written by dlscript (duality/asset_pipeline/source_code/script_scanner.h), not by hand: a property only if its
// type can be one.
#define DL_AUTO_FIELD(member) ::registry::detail::autoField<Self, &Self::member>(#member)
#define DL_AUTO_ACCESSOR(name, getter, setter) \
    ::registry::detail::autoAccessor<Self, &Self::getter, &Self::setter>(#name)

// Named enum values, after the enum's definition (in a header):
//     DL_ENUM(Screens, DL_ENUM_VALUE(Screens, Top), DL_ENUM_VALUE(Screens, Bottom))
#define DL_ENUM_VALUE(Enum, value) ::EnumValue{#value, int32_t(Enum::value)}
#define DL_ENUM(Enum, ...)                                                          \
    inline constexpr ::EnumValue dlEnumValues_##Enum[] = {__VA_ARGS__};             \
    inline constexpr ::EnumInfo dlEnumInfo_##Enum{                                  \
        #Enum, dlEnumValues_##Enum,                                                 \
        int(sizeof(dlEnumValues_##Enum) / sizeof(dlEnumValues_##Enum[0]))};        \
    constexpr const ::EnumInfo *dlEnumInfo(Enum) { return &dlEnumInfo_##Enum; }

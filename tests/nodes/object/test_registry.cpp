// Tests for the type registry (nodes/object/registry.h), as<T>, names and getNode.

#include "duality/core/state_machine.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/object/registry.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"
#include "tests/check.h"
#include "tests/host_platform.h"

#include <cstring>

// --- A "game" type, registered the way game code would ------------------------------

enum class Element : uint8_t { Fire = 0, Ice = 4 };
DL_ENUM(Element, DL_ENUM_VALUE(Element, Fire), DL_ENUM_VALUE(Element, Ice))

class Bow : public Node2D
{
    DL_NODE(Bow, Node2D)

public:
    int arrows = 10;
    Element element = Element::Fire;
    fx12 draw() const { return draw_; }
    void setDraw(fx12 d) { draw_ = d; setCalls++; }
    int setCalls = 0;

private:
    fx12 draw_ = 0.5_fx;
    bool loaded_ = true; // private: reachable because DL_NODE befriends the registry entry
};

DL_TYPE(Bow,
        DL_FIELD(arrows),
        DL_FIELD(element),
        DL_ACCESSOR(draw, draw, setDraw),
        DL_FIELD(loaded_));

// A script's registration as dlscript writes it: every public member listed, the ones that
// can't be properties left out by the compiler.
enum class Unnamed : uint8_t { A, B }; // no DL_ENUM: no names for the editor

class Quiver : public Node2D
{
    DL_NODE(Quiver, Node2D)

public:
    int arrows = 3;
    float weight = 1.5f;          // not a property type
    const int capacity = 12;      // const: can't be set
    Unnamed unnamed = Unnamed::A; // an enum without names
    int *spare = nullptr;         // a pointer to int: not a property type
    fx12 tension() const { return tension_; }
    void setTension(fx12 t) { tension_ = t; }
    float balance() const { return 0; }
    void setBalance(float) {}

private:
    fx12 tension_ = 1;
};

DL_TYPE(Quiver, DL_AUTO_FIELD(arrows), DL_AUTO_FIELD(weight), DL_AUTO_FIELD(capacity), DL_AUTO_FIELD(unnamed),
        DL_AUTO_FIELD(spare), DL_AUTO_ACCESSOR(tension, tension, setTension),
        DL_AUTO_ACCESSOR(balance, balance, setBalance));

// A script with a state machine, registered as dlscript writes it (the enum's DL_ENUM and the table too).
enum class Watch : uint8_t { Rest, Look };
DL_ENUM(Watch, DL_ENUM_VALUE(Watch, Rest), DL_ENUM_VALUE(Watch, Look))

class Sentry : public Node2D
{
    DL_NODE(Sentry, Node2D)

public:
    int looks = 0;
    void lookEnter() { looks++; }
    static constexpr StateEntry<Sentry, Watch> STATES[] = {{Watch::Rest}, {Watch::Look, &Sentry::lookEnter}};
    StateMachine<Sentry, Watch> brain;
};

constexpr StateTable<Sentry, Watch> SENTRY_TABLE{Sentry::STATES, 2};
[[maybe_unused]] const bool sentryTableWritten = (StateTable<Sentry, Watch>::written = &SENTRY_TABLE, true);

DL_TYPE(Sentry, DL_AUTO_FIELD(looks), DL_AUTO_FIELD(brain));

namespace {

void noPixels(Canvas &) {}
Texture regTexture = Texture::procedural("reg", 16, 16, noPixels);

template <class V>
V getValue(const Node &node, const char *property)
{
    V v{};
    node.type().findProperty(property)->get(node, &v);
    return v;
}

template <class V>
void setValue(Node &node, const char *property, V v)
{
    node.type().findProperty(property)->set(node, &v);
}

} // namespace

// --- Registry contents ----------------------------------------------------------------

TEST(registry_finds_types_by_name_and_id)
{
    registry::verify(); // no duplicate IDs among everything linked into the tests
    CHECK(registry::find("Node") == &Node::TYPE);
    CHECK(registry::find("Sprite2D") == &Sprite2D::TYPE);
    CHECK(registry::find(core::hashName("Bow")) == &Bow::TYPE);
    CHECK(registry::find("NoSuchType") == nullptr);
    CHECK(registry::count() >= 4);
}

TEST(registry_records_base_size_and_construction)
{
    CHECK(Node::TYPE.base == nullptr);
    CHECK(Node2D::TYPE.base == &Node::TYPE);
    CHECK(Sprite2D::TYPE.base == &Node2D::TYPE);
    CHECK(Bow::TYPE.base == &Node2D::TYPE);
    CHECK(Sprite2D::TYPE.size == sizeof(Sprite2D));
    CHECK(std::strcmp(Bow::TYPE.name, "Bow") == 0);

    // Construct through the registry into raw memory, as the loader will.
    alignas(Bow) unsigned char memory[sizeof(Bow)];
    Node *node = Bow::TYPE.construct(memory);
    CHECK(&node->type() == &Bow::TYPE);
    CHECK(node->as<Bow>()->arrows == 10); // default member values applied
    node->~Node();                       // virtual destructor: runs ~Bow
}

TEST(registry_a_state_machine_member_is_an_enum_property)
{
    const Property *p = Sentry::TYPE.findProperty("brain");
    CHECK(p && p->type == PropType::Enum && p->enumInfo == dlEnumInfo(Watch{}));
    Sentry s;
    setValue<int32_t>(s, "brain", int32_t(Watch::Look)); // the scene file's starting state
    CHECK(getValue<int32_t>(s, "brain") == int32_t(Watch::Look) && s.looks == 0);
    s.brain.process(s);
    CHECK(s.looks == 1); // entered on the first process
    setValue<int32_t>(s, "brain", int32_t(Watch::Rest)); // after the start: a change
    CHECK(getValue<int32_t>(s, "brain") == int32_t(Watch::Look));
    s.brain.process(s);
    CHECK(getValue<int32_t>(s, "brain") == int32_t(Watch::Rest));
}

TEST(type_of_an_object_is_its_most_derived_registered_type)
{
    Sprite2D sprite;
    Node &asNode = sprite;
    CHECK(&asNode.type() == &Sprite2D::TYPE);

    // A subclass that isn't registered reports its nearest registered ancestor.
    struct Unregistered : Sprite2D {};
    Unregistered u;
    CHECK(&u.type() == &Sprite2D::TYPE);
}

TEST(as_walks_the_base_chain)
{
    Sprite2D sprite;
    Node2D plain;
    Node &s = sprite, &p = plain;

    CHECK(s.as<Sprite2D>() == &sprite);
    CHECK(s.as<Node2D>() == &sprite);
    CHECK(s.as<Node>() == &sprite);
    CHECK(s.is<Node2D>());
    CHECK(p.as<Sprite2D>() == nullptr);
    CHECK(p.as<Bow>() == nullptr);

    const Node &cs = sprite;
    CHECK(cs.as<Sprite2D>() == &sprite);

    // Siblings at the same depth (Sprite2D and Bow both derive from Node2D) are told apart, and a type
    // never counts as one deeper than itself.
    Bow bow;
    Node &b = bow;
    CHECK(b.is<Node2D>() && b.is<Bow>() && !b.is<Sprite2D>());
    CHECK(!s.is<Bow>());
    CHECK(Sprite2D::TYPE.inherits(Node2D::TYPE) && !Node2D::TYPE.inherits(Sprite2D::TYPE));
    CHECK(Bow::TYPE.depth == Node2D::TYPE.depth + 1 && Node::TYPE.depth == 0);
}

// --- Properties ------------------------------------------------------------------------

TEST(properties_include_inherited_ones)
{
    const TypeInfo &t = Sprite2D::TYPE;
    CHECK(t.findProperty("zIndex") != nullptr);   // from Node2D
    CHECK(t.findProperty("texture") != nullptr);
    CHECK(t.findProperty("position") != nullptr); // from Node2D
    CHECK(t.findProperty("arrows") == nullptr);   // Bow's, not Sprite2D's
    CHECK(Node2D::TYPE.findProperty("texture") == nullptr);
    CHECK(t.findProperty(core::hashName("scale")) == t.findProperty("scale"));
}

TEST(auto_fields_keep_only_what_can_be_a_property)
{
    const TypeInfo &t = Quiver::TYPE;
    CHECK(t.findProperty("arrows") && t.findProperty("arrows")->type == PropType::Int);
    CHECK(t.findProperty("tension") && t.findProperty("tension")->type == PropType::Fx12);
    CHECK(!t.findProperty("weight") && !t.findProperty("capacity") && !t.findProperty("unnamed"));
    CHECK(!t.findProperty("spare") && !t.findProperty("balance"));
}

TEST(property_types_are_deduced)
{
    CHECK(Node2D::TYPE.findProperty("position")->type == PropType::Vector2);
    CHECK(Node2D::TYPE.findProperty("rotation")->type == PropType::Angle); // DL_ANGLE
    CHECK(Node2D::TYPE.findProperty("visible")->type == PropType::Bool);
    CHECK(Sprite2D::TYPE.findProperty("zIndex")->type == PropType::Int);
    CHECK(Sprite2D::TYPE.findProperty("texture")->type == PropType::Texture);
    CHECK(Bow::TYPE.findProperty("draw")->type == PropType::Fx12);

    const Property *screens = Sprite2D::TYPE.findProperty("screens");
    CHECK(screens->type == PropType::Enum);
    CHECK(screens->enumInfo != nullptr && screens->enumInfo->count == 3);
    CHECK(screens->enumInfo->find("Bottom")->value == int32_t(Screens::Bottom));
    CHECK(screens->enumInfo->find("Left") == nullptr);
    CHECK(std::strcmp(screens->enumInfo->find(int32_t(Screens::Both))->name, "Both") == 0);
}

TEST(properties_set_and_get_fields)
{
    Bow bow;
    setValue<int32_t>(bow, "arrows", 3);
    setValue<Vector2>(bow, "position", Vector2{5, 7});
    setValue<int32_t>(bow, "rotation", 8192);
    setValue<bool>(bow, "visible", false);
    setValue<int32_t>(bow, "element", int32_t(Element::Ice));
    setValue<bool>(bow, "loaded_", false);

    CHECK(bow.arrows == 3);
    CHECK(bow.position == (Vector2{5, 7}));
    CHECK(bow.rotation == 8192);
    CHECK(!bow.visible);
    CHECK(bow.element == Element::Ice);
    CHECK(!getValue<bool>(bow, "loaded_"));
    CHECK(getValue<int32_t>(bow, "arrows") == 3);
    CHECK(getValue<int32_t>(bow, "element") == 4);
    CHECK(getValue<Vector2>(bow, "position") == (Vector2{5, 7}));
}

TEST(accessor_properties_go_through_the_setter)
{
    Bow bow;
    setValue<fx12>(bow, "draw", 1.25_fx);
    CHECK(bow.draw() == 1.25_fx);
    CHECK(bow.setCalls == 1);
    CHECK(getValue<fx12>(bow, "draw") == 1.25_fx);
}

TEST(texture_property_acquires_vram_like_setTexture)
{
    host_platform::reset();
    Node2D root;
    Sprite2D sprite;
    root.addChild(sprite);
    SceneTree tree;
    tree.setRoot(root);

    setValue<Texture *>(sprite, "texture", &regTexture);
    CHECK(sprite.texture() == &regTexture);
    CHECK(regTexture.users(Engine::Main) == 1);
    CHECK(host_platform::counters().uploads[0] == 1); // top screen

    setValue<int32_t>(sprite, "screens", int32_t(Screens::Both));
    CHECK(regTexture.users(Engine::Sub) == 1);
    CHECK(getValue<int32_t>(sprite, "screens") == int32_t(Screens::Both));
    CHECK(getValue<Texture *>(sprite, "texture") == &regTexture);

    sprite.removeFromParent();
    CHECK(regTexture.users(Engine::Main) == 0 && regTexture.users(Engine::Sub) == 0);
}

// --- Names and paths ---------------------------------------------------------------------

namespace {

struct Tree
{
    Node2D root, sun, ring;
    Sprite2D moon, b0, b1;
    Tree()
    {
        root.setName("demo");
        sun.setName("sun");
        moon.setName("moon");
        ring.setName("ring");
        b0.setName("b0");
        b1.setName("b1");
        root.addChild(sun);
        sun.addChild(moon);
        sun.addChild(ring);
        ring.addChild(b0);
        ring.addChild(b1);
    }
};

} // namespace

TEST(find_node_by_path)
{
    Tree t;
    CHECK(t.root.findChild("sun") == &t.sun);
    CHECK(t.root.findNode("sun") == &t.sun);
    CHECK(t.root.findNode("sun/ring/b1") == &t.b1);
    CHECK(t.ring.findNode("..") == &t.sun);
    CHECK(t.b0.findNode("../b1") == &t.b1);
    CHECK(t.b0.findNode("../../moon") == &t.moon);
    CHECK(t.root.findNode(".") == &t.root);
    CHECK(t.root.findNode("") == &t.root);
    CHECK(t.root.findNode("sun/mon") == nullptr);
    CHECK(t.root.findNode("..") == nullptr);
    CHECK(t.root.findChild("su") == nullptr); // whole names only, not prefixes
    Node unnamed;
    CHECK(std::strcmp(unnamed.name(), "") == 0);
}

TEST(get_node_checks_existence_and_type)
{
    Tree t;
    CHECK(t.root.getNode<Sprite2D>("sun/moon") == &t.moon);
    CHECK(t.root.getNode<Node2D>("sun/moon") == &t.moon); // a Sprite2D is a Node2D
    CHECK_PANICS(t.root.getNode<Sprite2D>("sun/mon"));    // missing
    CHECK_PANICS(t.root.getNode<Sprite2D>("sun/ring"));   // a Node2D, not a Sprite2D
    CHECK_PANICS(t.root.getNode<Node>(".."));             // the root has no parent
}

TEST(get_node_panic_message_names_the_problem)
{
    Tree t;
    std::string message;
    try { t.root.getNode<Sprite2D>("sun/mon"); }
    catch (const test::Panic &p) { message = p.message; }
    CHECK(message.find("'sun' has no child 'mon'") != std::string::npos);

    try { t.root.getNode<Sprite2D>("sun/ring"); }
    catch (const test::Panic &p) { message = p.message; }
    CHECK(message.find("'ring' is a Node2D, not a Sprite2D") != std::string::npos);
}

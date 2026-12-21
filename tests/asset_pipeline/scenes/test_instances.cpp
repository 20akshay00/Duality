// Tests for scene instances (13c, docs/learning/scenes.html section 8): a node with
// "instance" is replaced by the instanced scene's nodes in the converter; the
// loader sees ordinary nodes.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/object/signal.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <cstring>
#include <map>
#include <string>

namespace {

class Pickup : public Node2D
{
    DL_NODE(Pickup, Node2D)

public:
    int value = 1;
    int collected = 0;
    Signal<int> taken;
    NodeRef<Node2D> shine; // inside the instance: "glow/shine"
    void collect(int v) { collected += v; }
};

class GoldPickup : public Pickup
{
    DL_NODE(GoldPickup, Pickup)

public:
    int shineSpeed = 2;
};

class Counter : public Node2D
{
    DL_NODE(Counter, Node2D)

public:
    int total = 0;
    void add(int v) { total += v; }
};

bool hasError(const ConvertResult &r, const char *part)
{
    for (const std::string &e : r.errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

// The scenes instances may name.
const std::map<std::string, std::string> SOURCES{
    {"pickup", R"({ "nodes": [
        { "name": "pickup", "type": "Pickup", "props": { "value": 5, "shine": "glow/shine" } },
        { "name": "glow", "type": "Node2D", "parent": ".", "props": { "position": [1, 2] } },
        { "name": "shine", "type": "Node2D", "parent": "glow" } ],
      "connections": [ { "from": ".", "signal": "taken", "to": ".", "method": "collect" } ] })"},
    // A scene with an instance of its own.
    {"pair", R"({ "nodes": [
        { "name": "pair", "type": "Node2D" },
        { "name": "left", "instance": "pickup", "parent": ".", "props": { "value": 7 } } ] })"},
    {"loop_a", R"({ "nodes": [ { "name": "a", "type": "Node2D" },
                               { "name": "b", "instance": "loop_b", "parent": "." } ] })"},
    {"loop_b", R"({ "nodes": [ { "name": "b", "type": "Node2D" },
                               { "name": "a", "instance": "loop_a", "parent": "." } ] })"},
};

std::optional<std::string> source(const std::string &name)
{
    auto it = SOURCES.find(name);
    return it == SOURCES.end() ? std::nullopt : std::optional<std::string>(it->second);
}

ConvertResult convert(const char *json)
{
    std::vector<std::string> names;
    for (const auto &entry : SOURCES)
        names.push_back(entry.first);
    return convertScene(json, names, {}, {}, {}, {}, source);
}

} // namespace

DL_TYPE(Pickup, DL_FIELD(value), DL_FIELD(shine), DL_SIGNAL(taken), DL_METHOD(collect));
DL_TYPE(GoldPickup, DL_FIELD(shineSpeed));
DL_TYPE(Counter, DL_METHOD(add));

TEST(instance_copies_the_scene_with_props_overrides_and_connections)
{
    ConvertResult r = convert(R"({ "nodes": [
        { "name": "level", "type": "Counter" },
        { "name": "coin", "instance": "pickup", "parent": ".",
          "props": { "position": [40, 80] }, "overrides": { "glow": { "position": [3, 4] } } },
        { "name": "extra", "type": "Node2D", "parent": "coin/glow" },
        { "name": "pair", "instance": "pair", "parent": "." } ],
      "connections": [ { "from": "coin", "signal": "taken", "to": ".", "method": "add" },
                       { "from": "pair/left", "signal": "taken", "to": ".", "method": "add" } ] })");
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    CHECK(r.ok());

    SceneData data{"level", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Counter *level = tree.root()->as<Counter>();
    CHECK(level != nullptr);

    // The instance's root: its name and place here, its scene's type and values,
    // this scene's props over them; its nodes under it; the override applied.
    Pickup *coin = level->getNode<Pickup>("coin");
    CHECK(coin && coin->value == 5 && coin->position == (Vector2{40, 80}));
    Node2D *glow = level->getNode<Node2D>("coin/glow");
    CHECK(glow && glow->position == (Vector2{3, 4}));
    CHECK(coin->shine.get() == level->getNode<Node2D>("coin/glow/shine")); // its NodeRef, still relative
    CHECK(level->getNode<Node2D>("coin/glow/extra") != nullptr);          // added under the instance

    // A nested instance; its value set by the scene that placed it.
    Pickup *left = level->getNode<Pickup>("pair/left");
    CHECK(left && left->value == 7 && left->getNode<Node2D>("glow/shine") != nullptr);

    // Connections: the instanced scene's own (taken -> collect), and this scene's.
    coin->taken.emit(3);
    left->taken.emit(4);
    CHECK(coin->collected == 3 && left->collected == 4);
    CHECK(level->total == 7);
}

TEST(instance_as_the_root_extends_the_scene)
{
    ConvertResult r = convert(R"({ "nodes": [
        { "name": "gold", "instance": "pickup", "props": { "value": 50 } },
        { "name": "sparkle", "type": "Node2D", "parent": "glow" } ] })");
    CHECK(r.ok());
    SceneData data{"gold", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    Pickup *gold = tree.root()->as<Pickup>();
    CHECK(gold && std::strcmp(gold->name(), "gold") == 0 && gold->value == 50);
    CHECK(gold->getNode<Node2D>("glow/sparkle") != nullptr);
}

TEST(instance_with_a_type_of_its_own)
{
    // A script on an instance: a type derived from the scene root's, with the scene's
    // values, nodes and connections, and properties of its own.
    ConvertResult r = convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "gold", "instance": "pickup", "type": "GoldPickup", "parent": ".",
          "props": { "shineSpeed": 5 } } ] })");
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    SceneData data{"r", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    GoldPickup *gold = tree.root()->getNode<GoldPickup>("gold");
    CHECK(gold && gold->value == 5 && gold->shineSpeed == 5);
    CHECK(gold->getNode<Node2D>("glow/shine") != nullptr);
    gold->taken.emit(2);
    CHECK(gold->collected == 2);
}

TEST(instance_errors)
{
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "pickp", "parent": "." } ] })"),
                   "x: unknown scene 'pickp' (scenes are scenes/NAME.scene.json, and maps) (did you mean"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "loop_a", "parent": "." } ] })"),
                   "scene 'loop_a' would contain itself (loop_a -> loop_b -> loop_a)"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "pickup", "type": "Counter", "parent": "." } ] })"),
                   "x: type 'Counter' doesn't derive from Pickup, the root type of scene 'pickup'"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "pickup", "parent": ".", "overrides": { "glo": { "visible": false } } } ] })"),
                   "overrides: scene 'pickup' has no node 'glo' (did you mean 'glow'?)"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D", "overrides": {} } ] })"),
                   "\"overrides\" belongs to instances"));
    // Properties are checked as usual, against the instance root's type.
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "pickup", "parent": ".", "props": { "valeu": 3 } } ] })"),
                   "x: Pickup has no property 'valeu' (did you mean 'value'?)"));
    // A node added inside an instance can't take the name of one of the instance's own nodes there.
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "r", "type": "Node2D" },
        { "name": "x", "instance": "pickup", "parent": "." },
        { "name": "shine", "type": "Node2D", "parent": "x/glow" } ] })"),
                   "two nodes have this path"));
    // Without sources (no game around it), instances aren't available.
    CHECK(hasError(convertScene(R"({ "nodes": [ { "name": "x", "instance": "pickup" } ] })"),
                   "instances aren't available here"));
}

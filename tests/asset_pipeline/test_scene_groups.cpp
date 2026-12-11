// Tests for a scene file's "groups" key: the converter writes it, the loader puts the nodes in
// their groups before they enter the tree, and an instance adds its own to its scene root's.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/io/scene_data.h"
#include "duality/nodes/tree/scene_tree.h"
#include "tests/check.h"

#include <map>
#include <string>

namespace {

class Thicket : public Node2D
{
    DL_NODE(Thicket, Node2D)

public:
    int burnableInReady = -1; // how many burnable nodes ready() found
    void ready() override { burnableInReady = tree()->nodesInGroup("burnable", nullptr, 0); }
};

bool hasError(const ConvertResult &r, const char *part)
{
    for (const std::string &e : r.errors)
        if (e.find(part) != std::string::npos)
            return true;
    return false;
}

const std::map<std::string, std::string> SOURCES{
    {"bush", R"({ "nodes": [ { "name": "bush", "type": "Node2D", "groups": ["burnable"] } ] })"},
};

ConvertResult convert(const char *json)
{
    auto source = [](const std::string &name) -> std::optional<std::string> {
        auto it = SOURCES.find(name);
        return it == SOURCES.end() ? std::nullopt : std::optional<std::string>(it->second);
    };
    return convertScene(json, {"bush"}, {}, {}, {}, {}, source);
}

std::string namesInGroup(SceneTree &tree, const char *group)
{
    std::string out;
    tree.forEachInGroup(group, [&](Node &node) { out += std::string(node.name()) + " "; });
    return out;
}

} // namespace

DL_TYPE(Thicket);

TEST(scene_groups_are_converted_and_loaded)
{
    ConvertResult r = convert(R"({ "nodes": [
        { "name": "Level", "type": "Thicket" },
        { "name": "Wall", "type": "Node2D", "parent": ".", "groups": ["burnable", "solid"] },
        { "name": "Bush", "instance": "bush", "parent": "." },
        { "name": "Torch", "instance": "bush", "parent": ".", "groups": ["light", "burnable"] } ] })");
    for (const std::string &e : r.errors)
        test::fail(__FILE__, __LINE__, "unexpected: " + e);
    CHECK(r.ok());

    SceneData data{"level", r.bytes.data(), uint32_t(r.bytes.size())};
    SceneTree tree;
    tree.loadScene(data);
    CHECK(namesInGroup(tree, "burnable") == "Wall Bush Torch "); // the scene's, then its own
    CHECK(namesInGroup(tree, "solid") == "Wall ");
    CHECK(namesInGroup(tree, "light") == "Torch ");
    CHECK(tree.root()->as<Thicket>()->burnableInReady == 3); // in their groups before ready()
    tree.unload();
    CHECK(namesInGroup(tree, "burnable") == ""); // freed with the scene
}

TEST(scene_groups_errors)
{
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "A", "type": "Node2D", "groups": "burnable" } ] })"),
                   "\"groups\" is a list of names"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "A", "type": "Node2D", "groups": [3] } ] })"),
                   "\"groups\" holds names"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "A", "type": "Node2D", "groups": ["x", "x"] } ] })"),
                   "group 'x' is listed twice"));
    CHECK(hasError(convert(R"({ "nodes": [ { "name": "A", "type": "Node2D", "grops": ["x"] } ] })"),
                   "did you mean"));
}

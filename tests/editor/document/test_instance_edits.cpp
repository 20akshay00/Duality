// Tests for editing what a scene's instances contain (editor/document/): finding which
// node of the file a path in the running scene belongs to, the instance roots, what an
// instance contains (as the tree lists it),
// SetPropertiesCommand writing a node's props or an instance's overrides, and nodes this
// file adds inside an instance (Godot's editable children).

#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/tree_edits/delete_node_command.h"
#include "editor/document/scene_queries/instance_insides.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "editor/document/tree_edits/rename_node_command.h"
#include "editor/document/scene_queries/instance_paths.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "tests/check.h"

namespace {

const char *WORLD = R"({ "nodes": [
    { "name": "world", "type": "Node2D" },
    { "name": "level", "instance": "level1", "parent": "." },
    { "name": "hud", "type": "CanvasLayer", "parent": "." },
    { "name": "hint", "type": "Label", "parent": "hud", "props": { "text": "hi", "position": [6, 4] } } ] }
)";
const char *LEVEL1 = R"({ "nodes": [
    { "name": "level1", "type": "Node2D" },
    { "name": "objects", "type": "Node2D", "parent": "." },
    { "name": "coin1", "instance": "coin", "parent": "objects", "props": { "position": [8, 8] } } ] })";
const char *COIN = R"({ "nodes": [ { "name": "coin", "type": "Area2D", "props": { "radius": 6 } },
    { "name": "sprite", "type": "Sprite2D", "parent": ".", "props": { "texture": "coin", "frame": 1 } } ] })";

SceneDocument world()
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("world.scene.json", WORLD, error));
    return doc;
}

std::optional<std::string> sources(const std::string &name)
{
    if (name == "level1")
        return std::string(LEVEL1);
    if (name == "coin")
        return std::string(COIN);
    return std::nullopt;
}

} // namespace

TEST(scene_document_finds_the_owner_of_a_running_scene_path)
{
    SceneDocument doc = world();
    std::string inner;
    CHECK(doc.ownerOf("", inner) == 0 && inner.empty());
    CHECK(doc.ownerOf("hud/hint", inner) == 3 && inner.empty());
    CHECK(doc.ownerOf("level/objects/coin1", inner) == 1 && inner == "objects/coin1");
    CHECK(doc.ownerOf("hud/hint/nothing", inner) == -1); // only an instance has insides
    CHECK(doc.nodeAtPath("hud") == 2 && doc.nodeAtPath("level/objects") == -1);

    doc.select(1, "objects/coin1");
    CHECK(doc.selectedPath() == "level/objects/coin1");
    doc.select(0);
    CHECK(doc.selectedPath().empty() && doc.selectedInner.empty());
}

TEST(instance_root_paths_reach_into_nested_instances)
{
    SceneDocument doc = world();
    const std::set<std::string> roots = instanceRootPaths(doc.file(), sources);
    CHECK(roots == (std::set<std::string>{"level", "level/objects/coin1"}));
}

TEST(set_properties_writes_props_and_undo_restores_them)
{
    SceneDocument doc = world();
    const std::string before = doc.text();
    const uint64_t revision = doc.revision();
    OrderedJson values = OrderedJson::object();
    values["position"] = OrderedJson::array({16, 8});
    values["rotation"] = 90;
    doc.execute(std::make_unique<SetPropertiesCommand>(3, "", values, "Move hint"));
    CHECK(doc.node(3)["props"]["position"] == OrderedJson::array({16, 8}));
    CHECK(doc.node(3)["props"].begin().key() == "text"); // an existing property keeps its place
    CHECK(doc.revision() == revision + 1 && doc.history().nextUndo()->label() == "Move hint");
    CHECK(doc.undo() && doc.text() == before && doc.revision() == revision + 2);
}

TEST(set_properties_inside_an_instance_writes_overrides)
{
    SceneDocument doc = world();
    const std::string before = doc.text();
    OrderedJson values = OrderedJson::object();
    values["position"] = OrderedJson::array({40, 16});
    doc.execute(std::make_unique<SetPropertiesCommand>(1, "objects/coin1", values, "Move coin1"));
    CHECK(doc.node(1)["overrides"]["objects/coin1"]["position"] == OrderedJson::array({40, 16}));
    CHECK(doc.text().find(R"("overrides": { "objects/coin1": { "position": [40, 16] } })") != std::string::npos);

    // null removes an override; the last one takes "overrides" with it.
    OrderedJson reset = OrderedJson::object();
    reset["position"] = nullptr;
    doc.execute(std::make_unique<SetPropertiesCommand>(1, "objects/coin1", reset, "Reset position"));
    CHECK(!doc.node(1).contains("overrides") && doc.text() == before);
    // Removing what isn't there changes nothing, and leaves no undo step.
    doc.execute(std::make_unique<SetPropertiesCommand>(1, "objects/coin1", reset, "Reset position"));
    CHECK(doc.text() == before && doc.history().nextUndo()->label() == "Reset position");
    CHECK(doc.undo() && doc.node(1).contains("overrides"));
    CHECK(doc.undo() && doc.text() == before && !doc.isDirty() && !doc.history().canUndo());
}

TEST(node_values_come_from_the_instanced_scenes_then_this_file)
{
    SceneDocument doc = world();
    // A plain node: its own props only.
    NodeValues hint = resolveNodeValues(doc.file(), 3, "", sources);
    CHECK(hint.type == "Label" && hint.instanceOf.empty() && hint.inherited.empty() && hint.own["text"] == "hi");

    // The instance itself: its scene's root.
    NodeValues level = resolveNodeValues(doc.file(), 1, "", sources);
    CHECK(level.type == "Node2D" && level.instanceOf == "level1" && level.own.empty());

    // Inside it, through a nested instance: coin1 is placed by level1 at [8, 8] ...
    NodeValues coin = resolveNodeValues(doc.file(), 1, "objects/coin1", sources);
    CHECK(coin.type == "Area2D" && coin.instanceOf == "level1");
    CHECK(coin.inherited["radius"] == 6 && coin.inherited["position"] == OrderedJson::array({8, 8}));
    // ... and this file overrides its sprite's frame.
    OrderedJson values = OrderedJson::object();
    values["frame"] = 3;
    doc.execute(std::make_unique<SetPropertiesCommand>(1, "objects/coin1/sprite", values, "Set frame"));
    NodeValues sprite = resolveNodeValues(doc.file(), 1, "objects/coin1/sprite", sources);
    CHECK(sprite.type == "Sprite2D" && sprite.inherited["texture"] == "coin" && sprite.inherited["frame"] == 1);
    CHECK(sprite.own["frame"] == 3);

    CHECK(resolveNodeValues(doc.file(), 1, "objects/nothing", sources).type.empty());
}

TEST(instance_insides_list_the_scene_below_its_root_through_nested_instances)
{
    const std::vector<InstanceInside> level = instanceInsides("level1", sources);
    CHECK(level.size() == 1);
    const InstanceInside &objects = level[0];
    CHECK(objects.name == "objects" && objects.path == "objects" && objects.type == "Node2D");
    CHECK(objects.children.size() == 1);
    const InstanceInside &coin = objects.children[0];
    CHECK(coin.path == "objects/coin1" && coin.instanceOf == "coin" && coin.type == "instance: coin");
    CHECK(coin.children.size() == 1);
    CHECK(coin.children[0].path == "objects/coin1/sprite" && coin.children[0].type == "Sprite2D");
    CHECK(coin.children[0].children.empty());

    // Each path is what the canvas selects: it resolves to that node's values.
    SceneDocument doc = world();
    CHECK(resolveNodeValues(doc.file(), 1, coin.children[0].path, sources).type == "Sprite2D");
    CHECK(instanceInsides("missing", sources).empty());
}

TEST(nodes_added_inside_an_instance_hang_from_its_insides)
{
    SceneDocument doc = world();
    const std::vector<InstanceInside> insides = instanceInsides("level1", sources);
    CHECK(insideChildNames(insides, "objects") == std::vector<std::string>({"coin1"}));
    CHECK(insideChildNames(insides, "") == std::vector<std::string>({"objects"}));
    CHECK(findInside(insides, "objects/coin1/sprite") && !findInside(insides, "objects/coin9"));

    // Added under "objects" inside the instance: its parent is a path into it; a name the
    // instance's own nodes have there is made unique.
    doc.execute(std::make_unique<AddNodeCommand>(1, OrderedJson{{"name", "coin1"}, {"type", "Node2D"}}, "objects",
                                                 insideChildNames(insides, "objects")));
    const int flag = doc.selected;
    CHECK(doc.nodeName(flag) == "coin2" && doc.node(flag)["parent"] == "level/objects");
    CHECK(flag == 2); // right after the instance
    CHECK(doc.parentOf(flag) == 1 && doc.innerParentOf(flag) == "objects");
    CHECK(doc.childrenOf(1).empty() && doc.childrenInside(1, "objects") == std::vector<int>({flag}));
    CHECK(doc.siblingsOf(flag) == std::vector<int>({flag}));
    std::string inner;
    CHECK(doc.ownerOf("level/objects/coin2", inner) == flag && inner.empty()); // the canvas picks it
    CHECK(doc.ownerOf("level/objects", inner) == 1 && inner == "objects");
    CHECK(doc.renameProblem(flag, "x").empty());

    // A child of the added node is an ordinary child.
    doc.execute(std::make_unique<AddNodeCommand>(flag, OrderedJson{{"name", "Shine"}, {"type", "Node2D"}}));
    const int shine = doc.selected;
    CHECK(doc.parentOf(shine) == flag && doc.innerParentOf(shine).empty());

    // Renaming the instance carries them; moving the added node out and back in.
    doc.execute(std::make_unique<RenameNodeCommand>(1, "stage"));
    CHECK(doc.node(flag)["parent"] == "stage/objects" && doc.node(shine)["parent"] == "stage/objects/coin2");
    doc.execute(std::make_unique<MoveNodeCommand>(flag, 0));
    CHECK(doc.nodePath(doc.selected) == "coin2" && doc.innerParentOf(doc.selected).empty());
    doc.execute(std::make_unique<MoveNodeCommand>(doc.selected, 1, -1, "objects", insideChildNames(insides, "objects")));
    CHECK(doc.nodePath(doc.selected) == "stage/objects/coin2" && doc.innerParentOf(doc.selected) == "objects");
    CHECK(doc.nodeAtPath("stage/objects/coin2/Shine") >= 0);

    // Deleting the instance deletes what was added inside it.
    doc.execute(std::make_unique<DeleteNodeCommand>(1));
    CHECK(doc.nodeAtPath("stage/objects/coin2") < 0 && doc.nodeAtPath("stage/objects/coin2/Shine") < 0);
    CHECK(doc.nodeCount() == 3); // world, hud, hint
}

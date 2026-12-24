// NodeRef values following the nodes they name (editor/document/tree_edits/follow_node_refs_command.h):
// after a rename, a move, a reparent to a new node, Make scene root and a group of moves, in props and in
// an instance's overrides, each one undo step.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/tree_edits/make_scene_root_command.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "editor/document/tree_edits/rename_node_command.h"
#include "editor/document/tree_edits/reparent_to_new_node_command.h"
#include "editor/document/undo/command_group.h"
#include "tests/check.h"

namespace {

const char *LEVEL = R"({ "nodes": [
    { "name": "Level", "type": "World", "props": { "walker": "Map/Objects/Walker", "title": "Ship" } },
    { "name": "Map", "instance": "map", "parent": ".", "overrides": { "Objects/Walker": { "gun": "../../../Ship/Gun" } } },
    { "name": "Ship", "type": "Ship", "parent": ".", "props": { "gun": "./Gun", "home": "../Dock" } },
    { "name": "Gun", "type": "Gun", "parent": "Ship", "props": { "home": "../../Nowhere" } },
    { "name": "Dock", "type": "Node2D", "parent": "." } ] })";

const char *MAP = R"({ "nodes": [
    { "name": "Map", "type": "Node2D" },
    { "name": "Objects", "type": "Node2D", "parent": "." },
    { "name": "Walker", "type": "Walker", "parent": "Objects" } ] })";

NodeRefSource source()
{
    return {[](const std::string &type, const std::string &property) {
                return (type == "World" && property == "walker") || (type == "Walker" && property == "gun") ||
                       (type == "Ship" && (property == "gun" || property == "home")) ||
                       (type == "Gun" && property == "home");
            },
            [](const std::string &name) { return name == "map" ? std::optional<std::string>(MAP) : std::nullopt; }};
}

SceneDocument loaded()
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    doc.setNodeRefSource(source());
    return doc;
}

std::string prop(const SceneDocument &doc, const std::string &path, const char *name)
{
    return doc.node(doc.nodeAtPath(path))["props"][name].get<std::string>();
}

std::string walkersGun(const SceneDocument &doc, const std::string &map)
{
    return doc.node(doc.nodeAtPath(map))["overrides"]["Objects/Walker"]["gun"].get<std::string>();
}

} // namespace

TEST(node_refs_follow_a_rename_in_one_undo_step)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<RenameNodeCommand>(2, "Boat"));
    CHECK(walkersGun(doc, "Map") == "../../../Boat/Gun");
    CHECK(prop(doc, "Boat", "gun") == "./Gun");               // still right: kept as written
    CHECK(prop(doc, "Boat/Gun", "home") == "../../Nowhere"); // led nowhere: left alone
    CHECK(doc.node(0)["props"]["title"] == "Ship");          // text, not a NodeRef
    const std::string after = doc.text();
    CHECK(doc.undo() && doc.text() == before && !doc.history().canUndo());
    CHECK(doc.redo() && doc.text() == after);

    // Into an instance: the path goes on inside it.
    doc.execute(std::make_unique<RenameNodeCommand>(1, "Stage"));
    CHECK(doc.node(0)["props"]["walker"] == "Stage/Objects/Walker");
    CHECK(walkersGun(doc, "Stage") == "../../../Boat/Gun");
}

TEST(node_refs_follow_a_move_of_either_end)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<MoveNodeCommand>(2, 4)); // Ship under Dock: it holds two and is named by one
    CHECK(prop(doc, "Dock/Ship", "home") == ".." && prop(doc, "Dock/Ship", "gun") == "./Gun");
    CHECK(walkersGun(doc, "Map") == "../../../Dock/Ship/Gun");
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<MoveNodeCommand>(1, 2)); // the map, with the Walker inside it, under Ship
    CHECK(doc.node(0)["props"]["walker"] == "Ship/Map/Objects/Walker");
    CHECK(walkersGun(doc, "Ship/Map") == "../../../Gun");
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<MoveNodeCommand>(2, 3)); // into its own child: refused, nothing changes
    CHECK(doc.text() == before && !doc.history().canUndo());
}

TEST(node_refs_follow_the_other_tree_edits)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<ReparentToNewNodeCommand>(std::vector<int>{2, 4},
                                                           OrderedJson{{"name", "Sea"}, {"type", "Node2D"}}));
    CHECK(prop(doc, "Sea/Ship", "home") == "../Dock" && walkersGun(doc, "Map") == "../../../Sea/Ship/Gun");
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<MakeSceneRootCommand>(2));
    CHECK(prop(doc, "", "home") == "Level/Dock" && prop(doc, "Level", "walker") == "Map/Objects/Walker");
    CHECK(walkersGun(doc, "Level/Map") == "../../../../Gun");
    CHECK(doc.undo() && doc.text() == before);

    auto group = std::make_unique<CommandGroup>("Two");
    group->add(std::make_unique<RenameNodeCommand>(2, "Boat"));
    group->add(std::make_unique<RenameNodeCommand>(4, "Quay"));
    doc.execute(std::move(group));
    CHECK(prop(doc, "Boat", "home") == "../Quay" && walkersGun(doc, "Map") == "../../../Boat/Gun");
    CHECK(doc.undo() && doc.text() == before);
}

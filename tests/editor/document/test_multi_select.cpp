// Tests for selecting several nodes and the edits that take them all
// (editor/document/open_scenes/scene_document.h, delete, duplicate, copy and paste, CommandGroup).

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/delete_node_command.h"
#include "editor/document/tree_edits/duplicate_node_command.h"
#include "editor/document/tree_edits/node_clipboard.h"
#include "editor/document/undo/command_group.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "tests/check.h"

namespace {

const char *SCENE = R"json({ "nodes": [
  { "name": "World", "type": "Node2D" },
  { "name": "A", "type": "Node2D", "parent": "." },
  { "name": "Inner", "type": "Node2D", "parent": "A" },
  { "name": "B", "type": "Node2D", "parent": "." },
  { "name": "C", "type": "Node2D", "parent": "." } ],
  "connections": [ { "from": "A", "signal": "ready", "to": "A/Inner", "method": "go" } ] })json";

SceneDocument load()
{
    SceneDocument doc;
    std::string error;
    doc.loadText("x.scene.json", SCENE, error);
    return doc;
}

} // namespace

TEST(selection_keeps_a_main_node_and_more)
{
    SceneDocument doc = load();
    doc.select(1);
    doc.toggleSelected(3); // Ctrl+click: in, and the main one
    CHECK(doc.selected == 3 && doc.isSelected(1) && doc.selection() == (std::vector<int>{3, 1}));
    doc.toggleSelected(3); // out again
    CHECK(doc.selected == 1 && doc.selection() == (std::vector<int>{1}));
    doc.selectMany({4, 1});
    CHECK(doc.selected == 4 && doc.isSelected(1) && !doc.isSelected(3));
    doc.select(2); // a plain click: only that one
    CHECK(doc.selection() == (std::vector<int>{2}));
}

TEST(outermost_counts_a_branch_once)
{
    SceneDocument doc = load();
    CHECK(scene_paths::outermost(doc.file(), {2, 1, 4, 1}) == (std::vector<int>{1, 4}));
    CHECK(scene_paths::outermost(doc.file(), {3, 0}) == (std::vector<int>{0}));
}

TEST(delete_and_duplicate_take_several_nodes)
{
    SceneDocument doc = load();
    const std::string before = doc.text();
    doc.execute(std::make_unique<DeleteNodeCommand>(std::vector<int>{2, 1, 4}));
    CHECK(doc.nodeCount() == 2 && doc.nodeName(1) == "B" && doc.file().connections.empty());
    CHECK(doc.history().nextUndo()->label() == "Delete 2 nodes");
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<DuplicateNodeCommand>(std::vector<int>{1, 4}));
    CHECK(doc.nodeCount() == 8 && doc.nodeAtPath("A2/Inner") >= 0 && doc.nodeAtPath("C2") >= 0);
    CHECK(doc.file().connections.size() == 2);
}

TEST(copy_and_paste_take_several_branches)
{
    SceneDocument doc = load();
    const std::string clip = copyNodeBranches(doc.file(), {1, 2, 3});
    const std::vector<NodeBranch> branches = readNodeBranches(clip);
    CHECK(branches.size() == 2 && branches[0].nodes.size() == 2 && branches[1].nodes.size() == 1);
    doc.execute(std::make_unique<PasteNodesCommand>(4, branches));
    CHECK(doc.nodeAtPath("C/A/Inner") >= 0 && doc.nodeAtPath("C/B") >= 0);
    CHECK(doc.history().nextUndo()->label() == "Paste 2 nodes");
}

TEST(a_command_group_is_one_step)
{
    SceneDocument doc = load();
    const std::string before = doc.text();
    auto group = std::make_unique<CommandGroup>("Move");
    for (int n : {1, 3})
        group->add(std::make_unique<SetPropertiesCommand>(n, "", OrderedJson{{"position", {8, 0}}}, "Move"));
    doc.execute(std::move(group));
    CHECK(doc.node(1)["props"]["position"][0] == 8 && doc.node(3)["props"]["position"][0] == 8);
    CHECK(doc.undo() && doc.text() == before);
}

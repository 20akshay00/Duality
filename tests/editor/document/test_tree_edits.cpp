// Tests for the commands that change a scene's tree (editor/document/): add, delete,
// duplicate and move nodes, with their paths and connections kept consistent, unique
// names, the selection, and undo back to the exact text.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/tree_edits/delete_node_command.h"
#include "editor/document/tree_edits/duplicate_node_command.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "tests/check.h"

namespace {

// level
//   hero          (connection hero/hat fell -> .)
//     hat
//       feather
//   coin
const char *SCENE = R"({ "nodes": [
    { "name": "level", "type": "Node2D" },
    { "name": "hero", "type": "Sprite2D", "parent": ".", "props": { "position": [10, 20] } },
    { "name": "hat", "type": "Sprite2D", "parent": "hero" },
    { "name": "feather", "type": "Node2D", "parent": "hero/hat" },
    { "name": "coin", "instance": "coin", "parent": "." } ],
  "connections": [ { "from": "hero/hat", "signal": "fell", "to": ".", "method": "onFell" } ] }
)";

SceneDocument loaded()
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", SCENE, error));
    return doc;
}

std::vector<std::string> paths(const SceneDocument &doc)
{
    std::vector<std::string> out;
    for (int i = 0; i < doc.nodeCount(); i++)
        out.push_back(doc.nodePath(i));
    return out;
}

} // namespace

TEST(scene_paths_unique_names_and_insertion)
{
    SceneDocument doc = loaded();
    const SceneFile &f = doc.file();
    CHECK(scene_paths::uniqueChildName(f, 0, "coin") == "coin2");
    CHECK(scene_paths::uniqueChildName(f, 0, "gem") == "gem");
    CHECK(scene_paths::uniqueChildName(f, 0, "coin", 4) == "coin"); // except itself
    CHECK(scene_paths::subtree(f, 1) == (std::vector<int>{1, 2, 3}));
    CHECK(scene_paths::insertionIndex(f, 0) == 5 && scene_paths::insertionIndex(f, 0, 0) == 1 &&
          scene_paths::insertionIndex(f, 0, 1) == 4);
    CHECK(scene_paths::isInside("hero/hat", "hero") && !scene_paths::isInside("heroine", "hero"));
}

TEST(add_node_goes_last_under_its_parent_with_a_unique_name)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<AddNodeCommand>(1, OrderedJson{{"name", "hat"}, {"type", "Sprite2D"}}));
    CHECK(paths(doc) == (std::vector<std::string>{"", "hero", "hero/hat", "hero/hat/feather", "hero/hat2", "coin"}));
    CHECK(doc.selected == 4 && doc.history().nextUndo()->label() == "Add hat");
    doc.execute(std::make_unique<AddNodeCommand>(0, OrderedJson{{"name", "coin"}, {"instance", "coin"}}));
    CHECK(doc.nodePath(6) == "coin2" && doc.nodeType(6) == "instance: coin");
    CHECK(doc.undo() && doc.undo() && doc.text() == before);
}

TEST(delete_node_takes_its_branch_and_connections)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<DeleteNodeCommand>(2)); // hero/hat
    CHECK(paths(doc) == (std::vector<std::string>{"", "hero", "coin"}));
    CHECK(doc.file().connections.empty() && doc.selected == 1); // its parent is selected
    CHECK(doc.undo() && doc.text() == before);
    doc.execute(std::make_unique<DeleteNodeCommand>(0)); // never the root
    CHECK(doc.text() == before);
}

TEST(duplicate_node_copies_the_branch_and_its_connections)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<DuplicateNodeCommand>(1)); // hero
    CHECK(paths(doc) ==
          (std::vector<std::string>{"", "hero", "hero/hat", "hero/hat/feather", "hero2", "hero2/hat", "hero2/hat/feather", "coin"}));
    CHECK(doc.node(4)["props"]["position"] == OrderedJson::array({10, 20}) && doc.selected == 4);
    CHECK(doc.file().connections.size() == 2 && doc.file().connections[1].value["from"] == "hero2/hat");
    CHECK(doc.undo() && doc.text() == before);
}

TEST(move_node_reparents_and_reorders_with_its_paths)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<MoveNodeCommand>(2, 4)); // hat (with feather) under coin
    CHECK(paths(doc) == (std::vector<std::string>{"", "hero", "coin", "coin/hat", "coin/hat/feather"}));
    CHECK(doc.file().connections[0].value["from"] == "coin/hat" && doc.selected == 3);
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<MoveNodeCommand>(4, 0, 0)); // coin first among the root's children
    CHECK(paths(doc) == (std::vector<std::string>{"", "coin", "hero", "hero/hat", "hero/hat/feather"}));
    CHECK(doc.undo() && doc.text() == before);

    doc.execute(std::make_unique<MoveNodeCommand>(1, 3)); // hero into its own feather: refused
    CHECK(doc.text() == before);

    // A name taken by the new siblings is made unique.
    doc.execute(std::make_unique<AddNodeCommand>(4, OrderedJson{{"name", "hat"}, {"type", "Node2D"}}));
    doc.execute(std::make_unique<MoveNodeCommand>(2, 4));
    CHECK(doc.nodePath(doc.selected) == "coin/hat2");
    CHECK(doc.redo() == false && doc.undo() && doc.redo() && doc.nodePath(doc.selected) == "coin/hat2");
}

TEST(a_command_that_changes_nothing_leaves_no_undo_step)
{
    SceneDocument doc = loaded();
    doc.execute(std::make_unique<MoveNodeCommand>(4, 0)); // coin is already the root's last child
    CHECK(!doc.isDirty() && !doc.history().canUndo());
}

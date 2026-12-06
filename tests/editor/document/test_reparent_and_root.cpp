// Reparent to new node and Make scene root (editor/document/tree_edits/reparent_to_new_node_command.h,
// make_scene_root_command.h): the tree, paths and connections after each, and undo.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/tree_edits/make_scene_root_command.h"
#include "editor/document/tree_edits/reparent_to_new_node_command.h"
#include "tests/check.h"

namespace {

const char *LEVEL = R"({ "nodes": [ { "name": "Level", "type": "Node2D" },
    { "name": "Sky", "type": "Node2D", "parent": "." },
    { "name": "Ship", "type": "Node2D", "parent": "." },
    { "name": "Hull", "type": "Sprite2D", "parent": "Ship" },
    { "name": "Coin", "type": "Sprite2D", "parent": "." } ],
  "connections": [ { "from": "Ship/Hull", "signal": "hit", "to": ".", "method": "onHit" } ] })";

std::string paths(const SceneDocument &doc)
{
    std::string out;
    for (int i = 0; i < doc.nodeCount(); i++)
        out += (i ? " " : "") + (i ? doc.nodePath(i) : doc.nodeName(0));
    return out;
}

} // namespace

TEST(reparent_to_new_node_wraps_the_selection_where_the_first_one_was)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    const std::string before = doc.text();
    doc.execute(std::make_unique<ReparentToNewNodeCommand>(std::vector<int>{4, 2, 3},
                                                            OrderedJson{{"name", "Node2D"}, {"type", "Node2D"}}));
    CHECK(paths(doc) == "Level Sky Node2D Node2D/Ship Node2D/Ship/Hull Node2D/Coin");
    CHECK(doc.selected == 2);
    CHECK(doc.file().connections[0].value["from"] == "Node2D/Ship/Hull");
    CHECK(doc.undo() && doc.text() == before);
}

TEST(make_scene_root_puts_the_old_root_under_the_new_one)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    const std::string before = doc.text();
    doc.execute(std::make_unique<MakeSceneRootCommand>(2));
    CHECK(paths(doc) == "Ship Hull Level Level/Sky Level/Coin");
    CHECK(!doc.node(0).contains("parent"));
    CHECK(doc.file().connections[0].value["from"] == "Hull" && doc.file().connections[0].value["to"] == "Level");
    CHECK(doc.undo() && doc.text() == before);
}

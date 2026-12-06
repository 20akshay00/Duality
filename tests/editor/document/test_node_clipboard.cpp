// Tests for copy and paste of nodes (editor/document/tree_edits/node_clipboard.h): a branch to text and
// back, pasted under another node, into another scene, with its inner connections.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/tree_edits/node_clipboard.h"
#include "tests/check.h"

namespace {

const char *SCENE = R"json({ "nodes": [
  { "name": "World", "type": "Node2D" },
  { "name": "Coin", "type": "Area2D", "parent": "." },
  { "name": "Sprite", "type": "Sprite2D", "parent": "Coin" },
  { "name": "Hud", "type": "Node2D", "parent": "." } ],
  "connections": [
  { "from": "Coin", "signal": "areaEntered", "to": "Coin/Sprite", "method": "flash" },
  { "from": "Coin", "signal": "areaEntered", "to": ".", "method": "onCoin" } ] })json";

SceneDocument load(const char *text)
{
    SceneDocument doc;
    std::string error;
    doc.loadText("x.scene.json", text, error);
    return doc;
}

} // namespace

TEST(node_clipboard_copies_a_branch_with_its_inner_connections)
{
    SceneDocument doc = load(SCENE);
    const std::optional<NodeBranch> b = readNodeBranch(copyNodeBranch(doc.file(), 1));
    CHECK(b && b->nodes.size() == 2 && !b->nodes[0].value.contains("parent"));
    CHECK(b && b->nodes[1].value["parent"] == ".");
    CHECK(b && b->connections.size() == 1 && b->connections[0].value["to"] == "Sprite"); // the one to World is left
    CHECK(!readNodeBranch("hello") && !readNodeBranch(R"({ "nodes": [] })"));
}

TEST(node_clipboard_pastes_under_a_node_and_undoes)
{
    SceneDocument doc = load(SCENE);
    const NodeBranch b = *readNodeBranch(copyNodeBranch(doc.file(), 1));
    doc.execute(std::make_unique<PasteNodesCommand>(3, b)); // under Hud
    CHECK(doc.nodeCount() == 6);
    CHECK(doc.nodeAtPath("Hud/Coin") >= 0 && doc.nodeAtPath("Hud/Coin/Sprite") >= 0);
    CHECK(doc.file().connections.size() == 3 && doc.file().connections[2].value["from"] == "Hud/Coin");
    CHECK(doc.file().connections[2].value["to"] == "Hud/Coin/Sprite");
    doc.execute(std::make_unique<PasteNodesCommand>(0, b)); // under World: the name is taken
    CHECK(doc.nodeAtPath("Coin2/Sprite") >= 0);
    doc.undo();
    doc.undo();
    CHECK(doc.nodeCount() == 4 && doc.file().connections.size() == 2);
}

TEST(node_clipboard_pastes_into_another_scene)
{
    SceneDocument from = load(SCENE);
    SceneDocument to = load(R"json({ "nodes": [ { "name": "Level", "type": "Node2D" } ] })json");
    to.execute(std::make_unique<PasteNodesCommand>(0, *readNodeBranch(copyNodeBranch(from.file(), 1))));
    CHECK(to.nodeAtPath("Coin/Sprite") >= 0 && to.selected == 1);
}

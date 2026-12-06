// Tests for Save branch as scene and Make local (editor/document/tree_edits/branch_scene.h).

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/tree_edits/branch_scene.h"
#include "tests/check.h"

namespace {

const char *SCENE = R"json({ "nodes": [
  { "name": "World", "type": "Node2D" },
  { "name": "Coin", "type": "Area2D", "parent": ".", "props": { "position": [8, 8] } },
  { "name": "Sprite", "type": "Sprite2D", "parent": "Coin", "props": { "texture": "coin" } } ],
  "connections": [
  { "from": "Coin", "signal": "areaEntered", "to": "Coin/Sprite", "method": "flash" },
  { "from": "Coin", "signal": "areaEntered", "to": ".", "method": "onCoin" },
  { "from": ".", "signal": "ready", "to": "Coin/Sprite", "method": "reset" } ] })json";

SceneDocument load(const std::string &text)
{
    SceneDocument doc;
    std::string error;
    doc.loadText("x.scene.json", text, error);
    return doc;
}

} // namespace

TEST(save_branch_as_scene_makes_an_instance)
{
    SceneDocument doc = load(SCENE);
    const std::string coinScene = branchSceneText(doc.file(), 1);
    SceneDocument coin = load(coinScene);
    CHECK(coin.nodeCount() == 2 && coin.nodeName(0) == "Coin" && coin.nodeAtPath("Sprite") == 1);
    CHECK(coin.file().connections.size() == 1 && coin.file().connections[0].value["to"] == "Sprite");

    auto command = std::make_unique<SaveBranchAsSceneCommand>(1, "coin");
    SaveBranchAsSceneCommand *c = command.get();
    doc.execute(std::move(command));
    CHECK(doc.nodeCount() == 2 && doc.node(1)["instance"] == "coin" && !doc.node(1).contains("props"));
    CHECK(doc.file().connections.size() == 1 && doc.file().connections[0].value["method"] == "onCoin");
    CHECK(c->droppedConnections() == 1); // World -> Coin/Sprite
    doc.undo();
    CHECK(doc.nodeCount() == 3 && doc.file().connections.size() == 3);
}

TEST(make_local_brings_the_scene_in)
{
    SceneDocument doc = load(SCENE);
    const std::string coinScene = branchSceneText(doc.file(), 1);
    SceneDocument level = load(R"json({ "nodes": [
      { "name": "Level", "type": "Node2D" },
      { "name": "Coin1", "instance": "coin", "parent": ".", "props": { "position": [40, 0] },
        "overrides": { "Sprite": { "texture": "gem" } } } ] })json");
    level.execute(std::make_unique<MakeLocalCommand>(1, coinScene));
    CHECK(level.nodeCount() == 3 && level.nodeType(1) == "Area2D" && level.nodeName(1) == "Coin1");
    CHECK(level.node(1)["props"]["position"][0] == 40); // the instance's over the scene root's
    const int sprite = level.nodeAtPath("Coin1/Sprite");
    CHECK(sprite == 2 && level.node(sprite)["props"]["texture"] == "gem");
    CHECK(level.file().connections.size() == 1 && level.file().connections[0].value["from"] == "Coin1");
    CHECK(level.file().connections[0].value["to"] == "Coin1/Sprite");
}

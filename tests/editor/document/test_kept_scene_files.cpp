// Tests for keptSceneFile (editor/document/scene_queries/kept_scene_files.h): another scene's file read
// once and kept while its text stays the same, read again when it changes.

#include "editor/document/scene_queries/kept_scene_files.h"
#include "editor/document/scene_queries/node_values.h"
#include "tests/check.h"

namespace {

const char *COIN = R"({ "nodes": [ { "name": "Coin", "type": "Area2D", "props": { "position": [1, 2] } } ] })";
const char *COIN_MOVED = R"({ "nodes": [ { "name": "Coin", "type": "Area2D", "props": { "position": [5, 6] } } ] })";

} // namespace

TEST(kept_scene_files_read_a_text_once_and_again_when_it_changes)
{
    const std::shared_ptr<const SceneFile> first = keptSceneFile("kept_test_coin", COIN);
    CHECK(first && first->nodes.size() == 1);
    CHECK(keptSceneFile("kept_test_coin", COIN) == first); // the same text: the same file, not read again
    const std::shared_ptr<const SceneFile> moved = keptSceneFile("kept_test_coin", COIN_MOVED);
    CHECK(moved && moved != first);
    CHECK(moved->nodes[0].value["props"]["position"][0] == 5);
    CHECK(first->nodes[0].value["props"]["position"][0] == 1); // a holder of the old one keeps it whole
    CHECK(keptSceneFile("kept_test_broken", "{ not a scene") == nullptr);
    CHECK(keptSceneFile("kept_test_broken", COIN) != nullptr);
}

TEST(kept_scene_files_follow_an_instanced_scene_that_changes)
{
    // What the inspector shows for an instance follows its scene's text, frame by frame.
    SceneFile level;
    std::string error;
    CHECK(readSceneFile(R"({ "nodes": [ { "name": "Level", "type": "Node2D" },
                                         { "name": "coin1", "instance": "kept_test_instanced", "parent": "." } ] })",
                        level, error));
    std::string coin = COIN;
    const SceneTextSource sources = [&](const std::string &name) -> std::optional<std::string> {
        return name == "kept_test_instanced" ? std::optional<std::string>(coin) : std::nullopt;
    };
    CHECK(resolveNodeValues(level, 1, "", sources).inherited["position"][0] == 1);
    coin = COIN_MOVED;
    CHECK(resolveNodeValues(level, 1, "", sources).inherited["position"][0] == 5);
}

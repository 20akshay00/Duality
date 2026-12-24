// The scene tree's pause marks (editor/document/scene_queries/process_modes.h): only on a node whose mode
// in force is not its parent's, an instance's root included.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/process_modes.h"
#include "tests/check.h"

namespace {

const char *LEVEL = R"({ "nodes": [ { "name": "Level", "type": "Node2D", "props": { "processMode": "Pausable" } },
    { "name": "Ship", "type": "Node2D", "parent": ".", "props": { "processMode": "Pausable" } },
    { "name": "Rules", "type": "Node", "parent": ".", "props": { "processMode": "Always" } },
    { "name": "Clock", "type": "Timer", "parent": "Rules" },
    { "name": "World", "type": "Node", "parent": "Rules", "props": { "processMode": "Pausable" } },
    { "name": "Beacon", "type": "Node", "parent": "Rules", "props": { "processMode": "Always" } },
    { "name": "Menu", "parent": ".", "instance": "menu" },
    { "name": "Tip", "type": "Node2D", "parent": "Menu", "props": { "processMode": "WhenPaused" } },
    { "name": "Still", "parent": ".", "instance": "menu", "props": { "processMode": "Inherit" } } ] })";
const char *MENU = R"({ "nodes": [ { "name": "Menu", "instance": "window" } ] })";
const char *WINDOW = R"({ "nodes": [ { "name": "Window", "type": "Control", "props": { "processMode": "WhenPaused" } } ] })";

} // namespace

TEST(process_modes_mark_nodes_that_differ_from_their_parent)
{
    const SceneTextSource sources = [](const std::string &name) -> std::optional<std::string> {
        return name == "menu" ? std::optional<std::string>(MENU) : name == "window" ? std::optional<std::string>(WINDOW) : std::nullopt;
    };
    const process_modes::ModeOfScene ofScene = [&](const std::string &name) { return process_modes::ofSceneRoot(name, sources); };
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    const char *expected[] = {"", "", "Always", "", "Pausable", "", "WhenPaused", "", ""};
    for (int i = 0; i < 9; i++)
        CHECK(process_modes::differingFromParent(doc.file(), i, ofScene) == expected[i]);
    CHECK(process_modes::ofSceneRoot("missing", sources).empty());
}

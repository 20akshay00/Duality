// Lock and group (editor/document/scene_queries/canvas_flags.h, set_canvas_flag_command.h): saved on the
// node's first line, undone, inherited by what's under a locked node, and what a canvas click
// on a node inside a group selects.

#include "duality/asset_pipeline/scenes/scene_converter.h"
#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/canvas_flags.h"
#include "editor/document/value_edits/set_canvas_flag_command.h"
#include "tests/check.h"

namespace {

const char *LEVEL = R"({ "nodes": [ { "name": "Level", "type": "Node2D" },
    { "name": "Ship", "type": "Node2D", "parent": "." },
    { "name": "Hull", "type": "Sprite2D", "parent": "Ship" },
    { "name": "Flag", "type": "Sprite2D", "parent": "Ship/Hull" },
    { "name": "Sky", "type": "Node2D", "parent": "." } ] })";

} // namespace

TEST(canvas_flags_lock_and_group_are_saved_and_undone)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    const std::string before = doc.text();
    doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{1, 4}, CanvasFlag::Locked, true));
    CHECK(doc.text().find(R"({ "name": "Ship", "type": "Node2D", "parent": ".", "locked": true })") != std::string::npos);
    CHECK(canvas_flags::has(doc.file(), 4, CanvasFlag::Locked) && !canvas_flags::has(doc.file(), 2, CanvasFlag::Locked));
    CHECK(canvas_flags::locked(doc.file(), 3) && !canvas_flags::locked(doc.file(), 0)); // under Ship: locked too
    CHECK(doc.undo() && doc.text() == before);
    doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{1}, CanvasFlag::Grouped, true));
    doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{1}, CanvasFlag::Grouped, false));
    CHECK(doc.text() == before); // off: no key
}

TEST(canvas_flags_a_click_inside_a_group_selects_its_outermost_grouped_node)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", LEVEL, error));
    CHECK(canvas_flags::groupOf(doc.file(), 3) == 3); // no groups: the node
    doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{2}, CanvasFlag::Grouped, true));
    CHECK(canvas_flags::groupOf(doc.file(), 3) == 2 && canvas_flags::groupOf(doc.file(), 2) == 2);
    doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{1}, CanvasFlag::Grouped, true));
    CHECK(canvas_flags::groupOf(doc.file(), 3) == 1);   // the outermost
    CHECK(canvas_flags::groupOf(doc.file(), 4) == 4);   // not under it
}

TEST(canvas_flags_mean_nothing_to_the_game_but_must_be_true_or_false)
{
    const ConvertResult ok = convertScene(R"({ "nodes": [ { "name": "Level", "type": "Node2D", "locked": true },
        { "name": "Ship", "type": "Node2D", "parent": ".", "grouped": false } ] })");
    CHECK(ok.errors.empty());
    const ConvertResult bad = convertScene(R"({ "nodes": [ { "name": "Level", "type": "Node2D", "locked": 1 } ] })");
    CHECK(bad.errors.size() == 1);
}

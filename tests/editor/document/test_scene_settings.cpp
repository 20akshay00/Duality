// SetSceneSettingsCommand (editor/document/value_edits/set_scene_settings_command.h): a scene's layout
// set from the canvas toolbar, written as the file's "layout" and "screen", undoable.

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/value_edits/set_scene_settings_command.h"
#include "tests/check.h"

#include <memory>
#include <string>

TEST(scene_settings_command_sets_layout_and_undoes)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("scenes/inventory.scene.json", R"({ "nodes": [ { "name": "Inventory", "type": "Node2D" } ] })",
                       error));
    CHECK(SetSceneSettingsCommand::read(doc.file()).layout == SceneLayout::Dual);

    doc.execute(std::make_unique<SetSceneSettingsCommand>(SceneSettings{SceneLayout::Single, Screen::Bottom}));
    const SceneSettings s = SetSceneSettingsCommand::read(doc.file());
    CHECK(s.layout == SceneLayout::Single && s.screen == Screen::Bottom);
    CHECK(doc.text().find("\"layout\": \"Single\",\n  \"screen\": \"Bottom\",\n  \"nodes\"") != std::string::npos);

    doc.execute(std::make_unique<SetSceneSettingsCommand>(SceneSettings{})); // Dual: the keys go
    CHECK(doc.text().find("layout") == std::string::npos);

    CHECK(doc.undo());
    CHECK(SetSceneSettingsCommand::read(doc.file()).screen == Screen::Bottom);
    CHECK(doc.undo());
    CHECK(SetSceneSettingsCommand::read(doc.file()).layout == SceneLayout::Dual);
}

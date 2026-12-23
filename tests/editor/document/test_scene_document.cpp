// Tests for the editor's scene document (editor/document/): the node tree read
// from parent paths, commands with undo and redo, and saving only real changes.

#include "editor/document/open_scenes/open_scenes.h"
#include "editor/document/tree_edits/add_root_node_command.h"
#include "editor/document/tree_edits/rename_node_command.h"
#include "editor/document/value_edits/set_editable_children_command.h"
#include "editor/document/value_edits/set_node_type_command.h"
#include "editor/document/value_edits/set_property_command.h"
#include "tests/check.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

const char *SCENE = R"({
  // the level
  "nodes": [
    { "name": "level", "type": "Node2D" },
    { "name": "hero", "type": "Sprite2D", "parent": ".", "props": { "texture": "robot", "position": [10, 20] } },
    { "name": "hat", "type": "Sprite2D", "parent": "hero" },
    { "name": "feather", "type": "Node2D", "parent": "hero/hat" }
  ],
  "connections": [
    { "from": "hero/hat", "signal": "fell", "to": ".", "method": "onFell" }
  ]
}
)";

SceneDocument loaded()
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", SCENE, error));
    return doc;
}

std::string readFile(const std::filesystem::path &path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

TEST(scene_document_reads_the_tree_from_parent_paths)
{
    SceneDocument doc = loaded();
    CHECK(doc.nodeCount() == 4 && doc.sceneName() == "level");
    CHECK(doc.nodePath(0) == "" && doc.nodePath(3) == "hero/hat/feather");
    CHECK(doc.parentOf(0) == -1 && doc.parentOf(1) == 0 && doc.parentOf(3) == 2);
    CHECK(doc.childrenOf(0) == std::vector<int>{1} && doc.childrenOf(1) == std::vector<int>{2});
    CHECK(doc.nodeType(1) == "Sprite2D");
    CHECK(doc.renameProblem(2, "").size() && doc.renameProblem(2, "a/b").size() && doc.renameProblem(2, "cap").empty());
}

TEST(scene_document_undoes_and_redoes_property_changes_in_order)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    CHECK(!doc.isDirty());

    doc.execute(std::make_unique<SetPropertyCommand>(1, "position", OrderedJson::array({32, 48})));
    doc.execute(std::make_unique<SetPropertyCommand>(1, "zIndex", OrderedJson(2)));
    doc.execute(std::make_unique<SetPropertyCommand>(1, "texture", std::nullopt)); // back to the default
    CHECK(doc.isDirty());
    CHECK(doc.text().find(R"("props": { "position": [32, 48], "zIndex": 2 })") != std::string::npos);
    CHECK(doc.history().nextUndo()->label() == "Reset texture");

    CHECK(doc.undo() && doc.undo() && doc.undo() && !doc.undo());
    CHECK(doc.text() == before && !doc.isDirty()); // the properties back in their order
    CHECK(doc.redo() && doc.redo());
    CHECK(doc.text().find(R"("texture": "robot", "position": [32, 48], "zIndex": 2)") != std::string::npos);

    // A new command after an undo drops what was undone.
    CHECK(doc.undo());
    doc.execute(std::make_unique<SetPropertyCommand>(3, "visible", OrderedJson(false)));
    CHECK(!doc.history().canRedo());
}

TEST(scene_document_drops_a_command_that_changes_nothing)
{
    // Found by comparing the text before and after (the one before kept from the last change).
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    const uint64_t revision = doc.revision();
    doc.execute(std::make_unique<SetPropertyCommand>(1, "position", OrderedJson::array({10, 20}))); // as it is
    CHECK(!doc.history().canUndo() && doc.revision() == revision && !doc.isDirty() && doc.text() == before);
    doc.execute(std::make_unique<SetPropertyCommand>(1, "position", OrderedJson::array({11, 20})));
    CHECK(doc.history().canUndo() && doc.revision() == revision + 1);
    CHECK(doc.text().find(R"("position": [11, 20])") != std::string::npos);
    doc.execute(std::make_unique<SetPropertyCommand>(1, "position", OrderedJson::array({11, 20}))); // as it is now
    CHECK(doc.revision() == revision + 1);
    CHECK(doc.undo() && doc.text() == before && !doc.history().canUndo());
}

TEST(scene_document_renames_a_node_with_its_descendants_and_connections)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<RenameNodeCommand>(1, "player"));
    CHECK(doc.nodePath(3) == "player/hat/feather" && doc.parentOf(3) == 2);
    CHECK(doc.file().connections[0].value["from"] == "player/hat");
    CHECK(doc.undo() && doc.text() == before);
    doc.execute(std::make_unique<RenameNodeCommand>(0, "world")); // the root: in no path
    CHECK(doc.nodeName(0) == "world" && doc.nodePath(1) == "hero");
}

TEST(scene_document_sets_a_node_type_in_place_and_undoes_it)
{
    SceneDocument doc = loaded();
    const std::string before = doc.text();
    doc.execute(std::make_unique<SetNodeTypeCommand>(1, "Hero")); // a script attached
    CHECK(doc.nodeType(1) == "Hero" && doc.history().nextUndo()->label() == "Set type to Hero");
    // "type" keeps its place: only that word of the line changes.
    CHECK(doc.text().find(R"({ "name": "hero", "type": "Hero", "parent": ".", "props")") != std::string::npos);
    CHECK(doc.undo() && doc.text() == before);
}

// The scene tree asks every row's children on every frame. Found from the paths each time,
// that was N^3 a frame: an 8x4 inventory grid (130 nodes) made the editor crawl.
TEST(scene_document_answers_a_large_tree_quickly_and_after_each_change)
{
    std::string text = R"({ "nodes": [ { "name": "View", "type": "Node2D" },
        { "name": "Slots", "type": "Node2D", "parent": "." })";
    for (int s = 0; s < 400; s++)
    {
        const std::string slot = "Slot" + std::to_string(s);
        text += R"(, { "name": ")" + slot + R"(", "type": "Node2D", "parent": "Slots" })";
        text += R"(, { "name": "Icon", "type": "Node2D", "parent": "Slots/)" + slot + R"(" })";
    }
    text += "] }";
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("grid.scene.json", text, error));
    const int count = doc.nodeCount(); // 802
    const auto start = std::chrono::steady_clock::now();
    size_t seen = 0;
    for (int frame = 0; frame < 3; frame++)
        for (int i = 0; i < count; i++)
            seen += doc.childrenOf(i).size() + size_t(doc.parentOf(i) + 1);
    const auto took = std::chrono::steady_clock::now() - start;
    CHECK(took < std::chrono::seconds(1)); // N^3: minutes
    CHECK(seen > 0 && doc.childrenOf(1).size() == 400 && doc.childrenOf(2) == std::vector<int>{3});
    CHECK(doc.parentOf(count - 1) == count - 2);

    // A rename moves the children's paths with it: the tree is the same.
    doc.execute(std::make_unique<RenameNodeCommand>(2, "First"));
    CHECK(doc.childrenOf(2) == std::vector<int>{3} && doc.parentOf(3) == 2 && doc.nodePath(3) == "Slots/First/Icon");
    // Another scene: the old answers go.
    CHECK(doc.loadText("level.scene.json", SCENE, error));
    CHECK(doc.childrenOf(0) == std::vector<int>{1} && doc.childrenOf(2) == std::vector<int>{3} && doc.parentOf(3) == 2);
}

TEST(scene_document_gives_an_instance_a_script_and_detaches_it)
{
    SceneDocument doc;
    std::string error;
    doc.loadText("x.scene.json", R"json({ "nodes": [ { "name": "World", "type": "Node2D" },
      { "name": "Coin", "instance": "coin", "parent": "." } ] })json", error);
    const std::string before = doc.text();
    doc.execute(std::make_unique<SetNodeTypeCommand>(1, "GoldCoin"));
    CHECK(doc.nodeType(1) == "GoldCoin");
    CHECK(doc.text().find(R"("name": "Coin", "type": "GoldCoin", "instance": "coin")") != std::string::npos);
    doc.execute(std::make_unique<SetNodeTypeCommand>(1, ""));
    CHECK(doc.text() == before && doc.history().nextUndo()->label() == "Detach script");
    CHECK(doc.undo() && doc.nodeType(1) == "GoldCoin");
}

TEST(scene_document_marks_an_instance_editable_in_its_head_line)
{
    SceneDocument doc;
    std::string error;
    CHECK(doc.loadText("level.scene.json", R"({ "nodes": [ { "name": "level", "type": "Node2D" },
        { "name": "coin", "instance": "coin", "parent": ".", "props": { "position": [8, 8] } } ] })", error));
    const std::string before = doc.text();
    doc.execute(std::make_unique<SetEditableChildrenCommand>(1, true));
    // Canonical place: after "parent", on the node's first line.
    CHECK(doc.text().find(R"({ "name": "coin", "instance": "coin", "parent": ".", "editable": true,)") != std::string::npos);
    doc.execute(std::make_unique<SetEditableChildrenCommand>(1, false));
    CHECK(doc.text() == before);
    CHECK(doc.undo() && doc.node(1).value("editable", false));
}

TEST(scene_document_saves_only_changes_and_keeps_the_history)
{
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "duality_test_document";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "level.scene.json";
    const std::string handWritten = "{ \"nodes\": [ {\"name\":\"level\",\"type\":\"Node2D\"} ] }"; // not canonical
    std::ofstream(file, std::ios::binary) << handWritten;

    SceneDocument doc;
    std::string error;
    CHECK(doc.load(file.string(), error));
    CHECK(doc.save(error));
    CHECK(readFile(file) == handWritten); // unchanged: not even reformatted

    doc.execute(std::make_unique<SetPropertyCommand>(0, "visible", OrderedJson(false)));
    CHECK(doc.save(error) && !doc.isDirty());
    CHECK(readFile(file) == doc.text()); // changed: the canonical text
    CHECK(doc.undo() && doc.isDirty());  // saving kept the history
    CHECK(doc.redo() && !doc.isDirty());
    std::filesystem::remove_all(dir);
}

TEST(an_untitled_scene_gets_its_root_then_its_file)
{
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "duality_test_untitled";
    std::filesystem::create_directories(dir);
    const std::string path = (dir / "intro.scene.json").string();

    OpenScenes scenes;
    SceneDocument &doc = scenes.openUntitled();
    CHECK(scenes.active() == &doc && doc.untitled() && doc.tabName() == "[empty]" && !doc.isDirty());
    CHECK(scenes.find("") == nullptr); // an untitled scene has no path to be found by
    std::string error;
    CHECK(!doc.saveAs(path, error) && !error.empty()); // no root yet
    CHECK(!std::filesystem::exists(path));

    doc.execute(std::make_unique<AddRootNodeCommand>("Node2D"));
    CHECK(doc.nodeCount() == 1 && doc.nodeName(0) == "Node2D" && doc.selected == 0);
    CHECK(doc.tabName() == "[unsaved]" && doc.isDirty());
    doc.execute(std::make_unique<AddRootNodeCommand>("Node3D")); // a scene has one root
    CHECK(doc.nodeCount() == 1 && doc.history().nextUndo()->label() == "Add root Node2D");
    CHECK(!doc.save(error)); // untitled: save needs a name

    CHECK(doc.undo() && doc.nodeCount() == 0 && !doc.isDirty() && doc.tabName() == "[empty]");
    CHECK(doc.redo());
    CHECK(doc.saveAs(path, error) && !doc.untitled() && !doc.isDirty());
    CHECK(doc.sceneName() == "intro" && doc.tabName() == "intro" && scenes.find(path) == &doc);
    CHECK(readFile(path) == doc.text());
    std::filesystem::remove_all(dir);
}

TEST(undo_history_knows_when_the_saved_state_is_gone)
{
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "duality_test_history";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "level.scene.json";
    std::ofstream(file, std::ios::binary) << SCENE;
    SceneDocument doc;
    std::string error;
    CHECK(doc.load(file.string(), error));

    doc.execute(std::make_unique<SetPropertyCommand>(1, "zIndex", OrderedJson(1)));
    CHECK(doc.save(error) && !doc.isDirty()); // saved with zIndex 1
    CHECK(doc.undo() && doc.isDirty());
    doc.execute(std::make_unique<SetPropertyCommand>(1, "zIndex", OrderedJson(2))); // the saved step is dropped
    CHECK(doc.undo() && doc.isDirty()); // the loaded state isn't the saved one any more
    CHECK(doc.redo() && doc.isDirty());
    std::filesystem::remove_all(dir);
}

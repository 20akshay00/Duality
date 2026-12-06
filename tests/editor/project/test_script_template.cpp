// Tests for "Attach script"'s files (editor/project/node_types/script_template.h): class and file
// names, the checks on name and folder, the base's #include, and the texts.

#include "duality/asset_pipeline/source_code/script_scanner.h"
#include "editor/project/node_types/script_template.h"
#include "editor/project/node_types/type_catalog.h"
#include "tests/check.h"

namespace {

TypeCatalog catalog()
{
    const char *REGISTRY = R"({ "types": [
        { "name": "Node", "base": "", "constructible": true },
        { "name": "Node2D", "base": "Node", "constructible": true },
        { "name": "Label", "base": "Node2D", "constructible": true },
        { "name": "Camera2D", "base": "Node2D", "constructible": true },
        { "name": "Sprite2D", "base": "Node2D", "constructible": true },
        { "name": "Walker", "base": "Node2D", "constructible": true },
        { "name": "Coin", "base": "Node2D", "constructible": true } ] })";
    const char *DOCS = R"({ "types": [
        { "name": "Sprite2D", "file": "C:/games/duality/duality/nodes/2d/canvas/sprite2d.h", "line": 30 },
        { "name": "Label", "file": "../../duality/nodes/2d/canvas/label.h", "line": 20 },
        { "name": "Camera2D", "file": "duality/nodes/2d/canvas/camera2d.h", "line": 20 },
        { "name": "Walker", "file": "source/actors/walker.h", "line": 8 },
        { "name": "Coin", "file": "source/platformer.cpp", "line": 99 } ] })";
    TypeCatalog c;
    std::string error;
    CHECK(c.load(REGISTRY, DOCS, error));
    c.markGameTypes([](const std::string &name) { return name != "Walker" && name != "Coin"; });
    return c;
}

} // namespace

TEST(script_names_come_from_the_node_name_and_the_class_name)
{
    CHECK(scriptClassName("player_ship") == "PlayerShip" && scriptClassName("player ship") == "PlayerShip");
    CHECK(scriptClassName("coin_2") == "Coin2" && scriptClassName("2fast") == "Fast" && scriptClassName("__") == "");
    CHECK(scriptFileStem("PlayerShip") == "player_ship" && scriptFileStem("HUDLabel") == "hud_label");
    CHECK(scriptFileStem("Sprite2D") == "sprite2d" && scriptFileStem("Area2DHelper") == "area2d_helper");
    // Nodes named after an asset.
    CHECK(assetNodeName("level1") == "Level1" && assetNodeName("characters/robot_walk") == "RobotWalk");
    CHECK(assetNodeName("ui/__") == "ui/__");
}

TEST(script_class_and_folder_are_checked)
{
    const TypeCatalog c = catalog();
    CHECK(scriptClassProblem("Player", c).empty());
    CHECK(!scriptClassProblem("", c).empty() && !scriptClassProblem("2D", c).empty());
    CHECK(!scriptClassProblem("my-node", c).empty() && !scriptClassProblem("class", c).empty());
    CHECK(scriptClassProblem("Sprite2D", c) == "there is a type called Sprite2D in the engine");
    CHECK(scriptClassProblem("Walker", c) == "there is a type called Walker in the game");

    CHECK(scriptFolderProblem("source").empty() && scriptFolderProblem("source/actors").empty());
    CHECK(scriptFolderProblem("source/").empty() && scriptFolderProblem("./source").empty());
    CHECK(!scriptFolderProblem("").empty() && !scriptFolderProblem("art").empty());
    CHECK(!scriptFolderProblem("source/../art").empty() && !scriptFolderProblem("C:/source").empty());
}

TEST(script_base_is_included_as_game_code_includes_it)
{
    const TypeCatalog c = catalog();
    std::string problem;
    CHECK(scriptBaseInclude(*c.find("Sprite2D"), "source", problem) == "duality/nodes/2d/canvas/sprite2d.h");
    CHECK(scriptBaseInclude(*c.find("Label"), "source", problem) == "duality/nodes/2d/canvas/label.h");
    CHECK(scriptBaseInclude(*c.find("Camera2D"), "source", problem) == "duality/nodes/2d/canvas/camera2d.h");
    CHECK(scriptBaseInclude(*c.find("Walker"), "source", problem) == "actors/walker.h");
    CHECK(scriptBaseInclude(*c.find("Walker"), "source/actors", problem) == "walker.h" && problem.empty());
    CHECK(scriptBaseInclude(*c.find("Walker"), "source/items", problem) == "../actors/walker.h");
    CHECK(scriptBaseInclude(*c.find("Coin"), "source", problem).empty() && problem.find("header") != std::string::npos);
    problem.clear();
    CHECK(scriptBaseInclude(*c.find("Node2D"), "source", problem).empty() && problem.find("build") != std::string::npos);
}

TEST(script_files_hold_one_class_in_one_header)
{
    const ScriptFiles f = scriptFiles("PlayerShip", "Sprite2D", "duality/nodes/2d/canvas/sprite2d.h", "source/");
    CHECK(f.headerPath == "source/player_ship.h");
    CHECK(f.header.find("#include \"duality/nodes/2d/canvas/sprite2d.h\"") != std::string::npos);
    CHECK(f.header.find("    DL_NODE(PlayerShip, Sprite2D)") != std::string::npos);
    CHECK(f.header.find("DL_TYPE") == std::string::npos); // the build registers it
    CHECK(f.header.find("{Class}") == std::string::npos && f.header.find("{Base}") == std::string::npos);
    // The lines the code editor opens at.
    auto lineText = [&](int line) {
        size_t at = 0;
        for (int l = 1; l < line; l++)
            at = f.header.find('\n', at) + 1;
        return f.header.substr(at, f.header.find('\n', at) - at);
    };
    CHECK(lineText(f.classLine) == "class PlayerShip : public Sprite2D");
    CHECK(lineText(f.readyLine) == "    void ready() override");
}

TEST(script_template_registers_as_a_script)
{
    // What the build would register for a new script: nothing yet (no public members).
    const ScriptFiles f = scriptFiles("PlayerShip", "Sprite2D", "duality/nodes/2d/canvas/sprite2d.h", "source/");
    const ScriptScan scan = scanScripts(f.header);
    CHECK(scan.classes.size() == 1 && scan.classes[0].name == "PlayerShip" && scan.classes[0].members.empty());
    CHECK(scriptRegistration(scan.classes, "player_ship.h", {}).find("DL_TYPE(PlayerShip);") != std::string::npos);
}

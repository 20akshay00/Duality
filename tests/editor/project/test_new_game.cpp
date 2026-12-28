// Tests for a new game's files (editor/project/project_list/new_game.h).

#include "editor/project/project_list/new_game.h"
#include "duality/asset_pipeline/project/project_file.h"
#include "editor/project/game_folder/editor_project.h"
#include "editor/project/project_list/project_list.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path &p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// A stand-in engine folder: the two files createGame copies.
fs::path fakeEngine(const fs::path &root)
{
    fs::create_directories(root / "engine" / "tools");
    std::ofstream(root / "engine" / "tools" / "icon.bmp", std::ios::binary) << "BM icon";
    fs::create_directories(root / "engine" / "tools" / "new_game");
    std::ofstream(root / "engine" / "tools" / "new_game" / "game_agents.md", std::ios::binary) << "the notes";
    return root / "engine";
}

} // namespace

TEST(new_game_name_follows_the_rom_name_rule)
{
    CHECK(newGameName("My Game!") == "my_game");
    CHECK(newGameName("  Space -- Race 2 ") == "space_--_race_2");
    CHECK(newGameName("caf\xc3\xa9") == "caf");
    CHECK(newGameName("!!!").empty());
}

TEST(new_game_writes_a_game_the_list_and_the_build_read)
{
    const fs::path root = fs::temp_directory_path() / "duality_new_game";
    fs::remove_all(root);
    fs::create_directories(root / "games");
    const fs::path engine = fakeEngine(root);

    std::string folder;
    CHECK(createGame((root / "games").generic_string(), "My Game", engine.generic_string(), false, folder).empty());
    CHECK(folder == normalProjectFolder((root / "games" / "my_game").generic_string()));

    ProjectFile settings;
    std::vector<std::string> errors;
    CHECK(readProjectFile(read(root / "games/my_game/project.json"), settings, errors));
    CHECK(settings.name == "my_game" && settings.title == "My Game" && settings.icon == "icon.bmp");
    CHECK(settings.startScene.empty());
    CHECK(read(root / "games/my_game/icon.bmp") == "BM icon");
    CHECK(fs::is_directory(root / "games/my_game/source") && fs::is_directory(root / "games/my_game/scenes"));
    CHECK(read(root / "games/my_game/Makefile").find("include $(DUALITY)/duality.mk") != std::string::npos);
    CHECK(read(root / "games/my_game/input.json").find("\"move_left\": [\"Left\"]") != std::string::npos);
    CHECK(read(root / "games/my_game/build.cmd").find("call \"%DUALITY_ENGINE%\\tools\\build.cmd\" %*") !=
          std::string::npos);
    CHECK(read(root / "games/my_game/run.cmd").find("%%e") != std::string::npos);
    // The scan finds it as a duality game.
    CHECK(scanForProjects({(root / "games").generic_string()}).size() == 1);

    // A second game of the same name: refused, the first left as it was.
    std::string again;
    CHECK(createGame((root / "games").generic_string(), "my game", engine.generic_string(), false, again)
              .find("already exists") != std::string::npos);
    CHECK(fs::exists(root / "games/my_game/project.json"));
    // A failed copy (no icon in the engine) leaves no folder behind.
    CHECK(!createGame((root / "games").generic_string(), "Other", (root / "nowhere").generic_string(), false, again).empty());
    CHECK(!fs::exists(root / "games/other"));
    CHECK(!createGame((root / "missing").generic_string(), "Game", engine.generic_string(), false, again).empty());
    fs::remove_all(root);
}

TEST(new_game_has_agent_notes_only_when_asked)
{
    const fs::path root = fs::temp_directory_path() / "duality_new_game_notes";
    fs::remove_all(root);
    fs::create_directories(root / "games");
    const std::string games = (root / "games").generic_string();
    const fs::path engine = fakeEngine(root);
    std::string folder;
    CHECK(createGame(games, "Plain", engine.generic_string(), false, folder).empty());
    CHECK(!fs::exists(root / "games/plain/AGENTS.md") && !fs::exists(root / "games/plain/CLAUDE.md"));
    CHECK(createGame(games, "Noted", engine.generic_string(), true, folder).empty());
    CHECK(read(root / "games/noted/AGENTS.md") == "the notes");
    CHECK(read(root / "games/noted/CLAUDE.md") == "@AGENTS.md\n");
    // An engine without the notes: refused, and nothing left behind.
    fs::remove(engine / "tools" / "new_game" / "game_agents.md");
    CHECK(!createGame(games, "Missing", engine.generic_string(), true, folder).empty());
    CHECK(!fs::exists(root / "games/missing"));
    fs::remove_all(root);
}

TEST(new_game_engine_record_holds_the_folder)
{
    const fs::path root = fs::temp_directory_path() / "duality_engine_record";
    fs::remove_all(root);
    fs::create_directories(root);
    CHECK(writeEngineFolderRecord(root.generic_string(), "C:/dev/duality").empty());
    const std::string text = read(root / ENGINE_FOLDER_RECORD);
#ifdef _WIN32
    CHECK(text == "C:\\dev\\duality");
#else
    CHECK(text == "C:/dev/duality");
#endif
    CHECK(!writeEngineFolderRecord("", "C:/dev/duality").empty());
    fs::remove_all(root);
}

TEST(new_game_gets_its_start_scene_from_the_editor)
{
    const fs::path root = fs::temp_directory_path() / "duality_new_game_start";
    fs::remove_all(root);
    fs::create_directories(root / "games");
    std::string folder;
    CHECK(createGame((root / "games").generic_string(), "Start", fakeEngine(root).generic_string(), false, folder).empty());
    EditorProject project;
    std::string error;
    CHECK(project.open(folder, error) && project.settings().startScene.empty());
    CHECK(project.setStartScene("intro", error) && project.settings().startScene == "intro");
    ProjectFile settings;
    std::vector<std::string> errors;
    CHECK(readProjectFile(read(fs::path(folder) / "project.json"), settings, errors));
    CHECK(settings.startScene == "intro" && settings.title == "Start"); // the rest kept
    fs::remove_all(root);
}

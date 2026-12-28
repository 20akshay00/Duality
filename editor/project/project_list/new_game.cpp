// See new_game.h.

#include "editor/project/project_list/new_game.h"

#include "duality/asset_pipeline/project/project_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/project/project_list/project_list.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

// The files a new game starts with, besides project.json and icon.bmp.

const char *const INPUT_JSON = R"(// The game's input actions: a name for what a button does, and the buttons that do it
// (core/input/input.h). Game code asks input::pressed("move_left"). The built-in ui_* actions,
// which menus use, are there without being listed.
{
  "move_left": ["Left"],
  "move_right": ["Right"],
  "move_up": ["Up"],
  "move_down": ["Down"]
}
)";

const char *const MAKEFILE = R"(# A duality game. Its settings are in project.json; duality.mk is the whole build.
# DUALITY, the engine's folder, is not written here, so the game can live anywhere: the editor
# passes its own, and build.cmd the one the editor recorded at its last start.
ifndef DUALITY
    $(error DUALITY is not set: build with build.cmd (Windows) or make DUALITY=/path/to/duality)
endif
include $(DUALITY)/duality.mk
)";

// The engine's build.cmd or run.cmd, called from the game's folder. %%e: a for variable in a script.
std::string engineScript(const char *what, const char *usage)
{
    return std::string("@echo off\nrem ") + usage +
           "\n"
           "rem The engine is the one the duality editor last started from: it writes its folder to\n"
           "rem %APPDATA%\\duality\\editor\\engine_folder.txt. Set DUALITY_ENGINE to use another.\n"
           "setlocal\n"
           "cd /d \"%~dp0\"\n"
           "set \"RECORD=%APPDATA%\\duality\\editor\\engine_folder.txt\"\n"
           "if not defined DUALITY_ENGINE if exist \"%RECORD%\" for /f \"usebackq delims=\" %%e in (\"%RECORD%\") do "
           "set \"DUALITY_ENGINE=%%e\"\n"
           "if not defined DUALITY_ENGINE (\n"
           "    echo No duality engine found: start the duality editor once, so it records its folder.\n"
           "    exit /b 1\n"
           ")\n"
           "call \"%DUALITY_ENGINE%\\tools\\" +
           what + "\" %*\n";
}

bool writeFile(const fs::path &path, const std::string &text)
{
    std::ofstream out(path, std::ios::binary);
    out << text;
    return bool(out);
}

} // namespace

std::string writeEngineFolderRecord(const std::string &settingsFolder, const std::string &engineFolder)
{
    if (settingsFolder.empty())
        return "no per-user settings folder";
    const fs::path file = utf8Path(settingsFolder) / ENGINE_FOLDER_RECORD;
    if (!writeFile(file, utf8Text(utf8Path(engineFolder).make_preferred())))
        return "can't write " + utf8Text(file);
    return "";
}

std::string newGameName(const std::string &typed)
{
    std::string name;
    for (char c : typed)
    {
        const unsigned char u = static_cast<unsigned char>(c);
        if ((u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || c == '-')
            name += c;
        else if (u >= 'A' && u <= 'Z')
            name += char(u - 'A' + 'a');
        else if (!name.empty() && name.back() != '_')
            name += '_'; // a space, a sign or a non-ASCII letter: one '_' for a run of them
    }
    while (!name.empty() && name.back() == '_')
        name.pop_back();
    return name;
}

std::string createGame(const std::string &parentFolder, const std::string &typed, const std::string &engineFolder,
                       bool agentNotes, std::string &gameFolder)
{
    const std::string name = newGameName(typed);
    if (name.empty())
        return "the name needs a letter or a digit (it names the game's folder and ROM)";
    std::error_code ec;
    const fs::path parent = utf8Path(parentFolder);
    if (parentFolder.empty() || !fs::is_directory(parent, ec))
        return "no folder " + normalProjectFolder(parentFolder);
    const fs::path folder = parent / utf8Path(name);
    if (fs::exists(folder, ec))
        return normalProjectFolder(utf8Text(folder)) + " already exists";
    if (!fs::create_directory(folder, ec))
        return "can't make " + normalProjectFolder(utf8Text(folder)) + (ec ? ": " + ec.message() : "");

    ProjectFile settings;
    settings.name = name;
    settings.title = typed.find_first_not_of(' ') == std::string::npos ? name : typed;
    settings.icon = "icon.bmp";
    bool ok = writeFile(folder / "project.json", writeProjectFile(settings)) &&
              writeFile(folder / "input.json", INPUT_JSON) && writeFile(folder / "Makefile", MAKEFILE) &&
              writeFile(folder / "build.cmd", engineScript("build.cmd", "Build this game:  build  /  build clean  /  build pc")) &&
              writeFile(folder / "run.cmd", engineScript("run.cmd", "Build this game and run it:  run  /  run desmume  /  run pc"));
    ok = ok && fs::create_directory(folder / "source", ec) && fs::create_directory(folder / "scenes", ec);
    ok = ok && fs::copy_file(utf8Path(engineFolder) / "tools" / "icon.bmp", folder / "icon.bmp", ec);
    if (agentNotes)
        ok = ok &&
             fs::copy_file(utf8Path(engineFolder) / "tools" / "new_game" / "game_agents.md", folder / "AGENTS.md", ec) &&
             writeFile(folder / "CLAUDE.md", "@AGENTS.md\n");
    if (!ok)
    {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
        return "can't write the game's files in " + normalProjectFolder(utf8Text(folder)) +
               (ec ? ": " + ec.message() : "");
    }
    gameFolder = normalProjectFolder(utf8Text(folder));
    return "";
}

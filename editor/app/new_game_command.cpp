#include "editor/app/new_game_command.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "editor/app/editor_executable.h"
#include "editor/app/editor_settings.h"
#include "editor/project/project_list/new_game.h"

#include <cstdio>
#include <filesystem>

int runNewGameCommand(const std::vector<std::string> &args)
{
    bool agentNotes = false;
    std::vector<std::string> names;
    for (const std::string &a : args)
    {
        if (a == "--agent-notes")
            agentNotes = true;
        else if (a.rfind("--", 0) == 0)
        {
            std::fprintf(stderr, "--new-game: unknown option %s\n", a.c_str());
            return 1;
        }
        else
            names.push_back(a);
    }
    if (names.size() != 2)
    {
        std::fprintf(stderr, "usage: duality-editor --new-game FOLDER TITLE [--agent-notes]\n"
                             "FOLDER is the folder the game's own folder goes in; quote a TITLE with spaces.\n");
        return 1;
    }
    std::error_code ec;
    const std::filesystem::path parent = std::filesystem::absolute(utf8Path(names[0]), ec).lexically_normal();
    const std::string engine = editorEngineFolder();
    std::string folder;
    if (const std::string problem = createGame(ec ? names[0] : utf8Text(parent), names[1], engine, agentNotes, folder);
        !problem.empty())
    {
        std::fprintf(stderr, "--new-game: %s\n", problem.c_str());
        return 1;
    }
    EditorSettings settings;
    settings.load();
    if (const std::string problem = writeEngineFolderRecord(settings.folder(), engine); !problem.empty())
        std::fprintf(stderr, "the engine's folder isn't recorded for the game's build.cmd (set DUALITY_ENGINE): %s\n",
                     problem.c_str());
    std::printf("%s\n", folder.c_str());
    return 0;
}

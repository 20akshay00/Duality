// The duality editor (docs/editor-plan.md).
//
//   duality-editor [GAME_FOLDER]
//   duality-editor --new-game FOLDER TITLE [--agent-notes]
//
// Opens GAME_FOLDER (one with a project.json), else the last project opened. --new-game makes a game
// and opens no window (new_game_command.h).
// Hidden: --crash-test crashes on purpose, before any window opens, to check the crash report
// (tools/crash_test.sh).

#include "editor/app/editor_app.h"
#include "editor/app/new_game_command.h"

#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char **argv)
{
    const std::string first = argc > 1 ? argv[1] : "";
    if (first == "--new-game")
        return runNewGameCommand(std::vector<std::string>(argv + 2, argv + argc));
    if (first.rfind("--", 0) == 0 && first != "--crash-test")
    {
        const bool help = first == "--help";
        std::fprintf(help ? stdout : stderr, "usage: duality-editor [GAME_FOLDER]\n"
                                             "       duality-editor --new-game FOLDER TITLE [--agent-notes]\n");
        return help ? 0 : 1;
    }
    EditorApp app;
    if (first == "--crash-test")
        return app.run("", true);
    return app.run(first);
}

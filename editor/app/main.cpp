// The duality editor (docs/editor-plan.md).
//
//   duality-editor [GAME_FOLDER]
//
// Opens GAME_FOLDER (one with a project.json), else the last project opened.
// Hidden: --crash-test crashes on purpose, before any window opens, to check the crash report
// (tools/crash_test.sh).

#include "editor/app/editor_app.h"

#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

#include <string>

int main(int argc, char **argv)
{
    EditorApp app;
    const std::string first = argc > 1 ? argv[1] : "";
    if (first == "--crash-test")
        return app.run("", true);
    return app.run(first);
}

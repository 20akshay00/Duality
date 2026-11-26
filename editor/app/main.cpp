// The duality editor (docs/editor-plan.md).
//
//   duality-editor [GAME_FOLDER]
//
// Opens GAME_FOLDER (one with a project.json), else the last project opened.

#include "editor/app/editor_app.h"

#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

int main(int argc, char **argv)
{
    EditorApp app;
    return app.run(argc > 1 ? argv[1] : "");
}

// The PC host's entry point.
//
//   node_tree.exe [--scene NAME] [--scenes DIR] [--shapes] [--paused] [--monitor] [--scale N] [--mute] [--card DIR]
//
// Unlike the DS, the PC reads the scene files themselves (no dlscene step) and
// keeps watching them (scene_files.h): saving a scene file reloads it while the
// game runs. It starts in --scene, or the Makefile's START_SCENE, or the only
// scene there is. The last four are debug options (host_options.h), which the editor's
// Play passes; --mute plays no sound (SDL's dummy audio driver); --card names a folder standing
// in for the SD card (save/card.h; or DUALITY_CARD_DIR).

#include "duality/app.h"
#include "duality/pc_tools/pc_tools.h"
#include "duality/pc_tools/scene_files.h"
#include "duality/platform/pc/host_options.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern const char *const dlStartScene;      // build/pc/start_scene.cpp: START_SCENE ("" if unset)
extern const char *const dlStartSceneOther; // and START_SCENE_OTHER

namespace {

[[noreturn]] void fail(const std::string &message)
{
    std::fprintf(stderr, "%s\n", message.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality", message.c_str(), nullptr);
    std::exit(1);
}

} // namespace

int main(int argc, char **argv)
{
    // --scene alone (Play's "this scene") starts that scene alone; --scene-other adds one.
    std::string start = dlStartScene, other = dlStartSceneOther, dir = "scenes";
    for (int i = 1; i < argc; i++)
    {
        if (std::strcmp(argv[i], "--scene") == 0 && i + 1 < argc)
        {
            start = argv[++i];
            other.clear();
        }
        else if (std::strcmp(argv[i], "--scene-other") == 0 && i + 1 < argc)
            other = argv[++i];
        else if (std::strcmp(argv[i], "--scenes") == 0 && i + 1 < argc)
            dir = argv[++i];
        else if (std::strcmp(argv[i], "--shapes") == 0)
            hostOptions().showShapes = true;
        else if (std::strcmp(argv[i], "--paused") == 0)
            hostOptions().startPaused = true;
        else if (std::strcmp(argv[i], "--monitor") == 0)
            hostOptions().openMonitor = true;
        else if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc)
            hostOptions().scale = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--mute") == 0)
            SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"); // before the platform starts SDL's audio
        else if (std::strcmp(argv[i], "--card") == 0 && i + 1 < argc)
        {
#ifdef _WIN32
            _putenv_s("DUALITY_CARD_DIR", argv[++i]); // the C library's environment, which getenv reads
#else
            setenv("DUALITY_CARD_DIR", argv[++i], 1);
#endif
        }
        else
            fail(std::string("unknown argument '") + argv[i] +
                 "'\nusage: [--scene NAME] [--scene-other NAME] [--scenes DIR] [--shapes] [--paused] [--monitor] "
                 "[--scale N] [--mute] [--card DIR]");
    }

    pc_tools::install(); // the resource monitor, scene-file reloading, overlays

    // Errors in other scenes don't stop the game: they're shown over it until fixed.
    scene_files::loadAll(dir);
    std::vector<std::string> names = scene_files::names();
    if (start.empty() && names.size() == 1)
        start = names.front();

    std::string list;
    for (const std::string &n : names)
        list += " " + n;
    if (scene_files::hasErrors(start))
        fail("scene '" + start + "' has errors (listed in the console)");
    if (start.empty())
        fail("several scenes: choose one with --scene NAME (scenes:" + list + ")");
    bool known = false;
    for (const std::string &n : names)
        known = known || n == start;
    if (!known)
        fail("no scene '" + start + "' (scenes:" + list + ")");

    if (!other.empty() && scene_files::hasErrors(other))
        fail("scene '" + other + "' has errors (listed in the console)");
    app::run(start.c_str(), other.c_str());
}

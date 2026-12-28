// The PC host's entry point.
//
//   node_tree.exe [--scene NAME] [--scenes DIR] [--shapes] [--paused] [--monitor] [--scale N] [--mute] [--card DIR]
//                 [--window X Y W H] [--input FILE] [--frames N] [--capture F1,F2 PATH] [--show] [--record FILE] [--print NODE:PROPERTY]
//                 [--player N] [--step]
//
// Unlike the DS, the PC reads the scene files themselves (no dlscene step) and
// keeps watching them (scene_files.h): saving a scene file reloads it while the
// game runs. It starts in --scene, or the Makefile's START_SCENE, or the only
// scene there is. The options after --scenes are debug options (host_options.h), which the editor's
// Play passes; --mute plays no sound (SDL's dummy audio driver); --card names a folder standing
// in for the SD card (save/card.h; or DUALITY_CARD_DIR). The replay options (host_options.h):
// --input plays an input script (platform/pc/input_script/), --frames quits after N frames,
// --capture saves both screens at the given frames, --show shows a replay's window, --record
// writes the play as a script, --print writes a node's property when the host quits
// (pc_tools/node_values.h). --step lets a program play, a few frames at a time, over stdin and stdout
// (pc_tools/step_session.h). --player tells apart games that run side by side to play together.

#include "duality/app.h"
#include "duality/nodes/lockstep/local_play.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/render/textures/live_camera.h"
#include "duality/pc_tools/pc_tools.h"
#include "duality/pc_tools/scene_files.h"
#include "duality/pc_tools/step_session.h"
#include "duality/platform/pc/host_options.h"
#include "duality/platform/pc/local_link/udp_link.h"
#include "duality/platform/platform.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // lets SDL adapt main() where a platform needs it

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern const char *const dlStartScene;      // build/pc/start_scene.cpp: START_SCENE ("" if unset)
extern const char *const dlStartSceneOther; // and START_SCENE_OTHER
extern const bool dlLowProcessorMode;        // LOW_PROCESSOR_MODE (project.json's lowProcessorMode)

namespace {

[[noreturn]] void fail(const std::string &message)
{
    std::fprintf(stderr, "%s\n", message.c_str());
    if (!hostOptions().replaying()) // a replay has nobody to close a message box
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality", message.c_str(), nullptr);
    std::exit(1);
}

// Arguments come from a script, a terminal or the editor, never from a double click: the message goes where they
// read it, and no message box waits for someone to close it.
[[noreturn]] void failArguments(const std::string &message)
{
    std::fprintf(stderr, "%s\n", message.c_str());
    std::exit(1);
}

// "60,120,300" -> {60, 120, 300}; every frame 0 or above.
std::vector<int> captureFrames(const char *list)
{
    std::vector<int> frames;
    const char *p = list;
    while (*p)
    {
        char *end = nullptr;
        const long f = std::strtol(p, &end, 10);
        if (end == p || f < 0 || f > 1'000'000 || (*end != ',' && *end != '\0'))
            failArguments(std::string("--capture needs frames like 60,120, not '") + list + "'");
        frames.push_back(int(f));
        p = *end == ',' ? end + 1 : end;
    }
    return frames;
}

} // namespace

int main(int argc, char **argv)
{
    // --scene alone (Play's "this scene") starts that scene alone; --scene-other adds one.
    std::string start = dlStartScene, other = dlStartSceneOther, dir = "scenes";
    idle_frames::setEnabled(dlLowProcessorMode);
    camera::reserveMemory(); // for any game: a scene reloaded while it runs may be the first with a camera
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
        else if (std::strcmp(argv[i], "--step") == 0)
            hostOptions().step = true;
        else if (std::strcmp(argv[i], "--remote") == 0)
            hostOptions().remote = true;
        else if (std::strcmp(argv[i], "--scale") == 0 && i + 1 < argc)
            hostOptions().scale = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--window") == 0 && i + 4 < argc)
        {
            std::array<int, 4> window;
            for (int &number : window)
                number = std::atoi(argv[++i]);
            if (window[2] <= 0 || window[3] <= 0)
                failArguments("--window needs a position and a size above 0: X Y W H");
            hostOptions().window = window;
        }
        else if (std::strcmp(argv[i], "--player") == 0 && i + 1 < argc)
            hostOptions().player = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--mute") == 0)
            SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"); // before the platform starts SDL's audio
        else if (std::strcmp(argv[i], "--input") == 0 && i + 1 < argc)
            hostOptions().inputPath = argv[++i];
        else if (std::strcmp(argv[i], "--record") == 0 && i + 1 < argc)
            hostOptions().recordPath = argv[++i];
        else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
        {
            hostOptions().frames = std::atoi(argv[++i]);
            if (hostOptions().frames <= 0)
                failArguments(std::string("--frames needs a number of frames above 0, not '") + argv[i] + "'");
        }
        else if (std::strcmp(argv[i], "--capture") == 0 && i + 2 < argc)
        {
            hostOptions().captureFrames = captureFrames(argv[++i]);
            hostOptions().capturePath = argv[++i];
        }
        else if (std::strcmp(argv[i], "--camera") == 0 && i + 1 < argc)
            hostOptions().cameraPath = argv[++i];
        else if (std::strcmp(argv[i], "--print") == 0 && i + 1 < argc)
            hostOptions().prints.push_back(argv[++i]);
        else if (std::strcmp(argv[i], "--show") == 0)
            hostOptions().showReplay = true;
        else if (std::strcmp(argv[i], "--card") == 0 && i + 1 < argc)
        {
#ifdef _WIN32
            _putenv_s("DUALITY_CARD_DIR", argv[++i]); // the C library's environment, which getenv reads
#else
            setenv("DUALITY_CARD_DIR", argv[++i], 1);
#endif
        }
        else
            failArguments(std::string("unknown argument '") + argv[i] +
                          "'\nusage: [--scene NAME] [--scene-other NAME] [--scenes DIR] [--shapes] [--paused] [--monitor] "
                          "[--scale N] [--window X Y W H] [--mute] [--card DIR] [--input FILE] [--frames N] [--capture F1,F2 PATH] [--show] "
                          "[--record FILE] [--print NODE:PROPERTY] [--player N] [--step]");
    }
    if (hostOptions().step)
    {
        if (!hostOptions().inputPath.empty() || hostOptions().frames > 0 || !hostOptions().captureFrames.empty() || hostOptions().remote)
            failArguments("--step can't be used with --input, --frames, --capture or --remote: its requests do what they do");
        step_session::start();
    }
    if (hostOptions().replaying())
    {
        if (hostOptions().startPaused)
            failArguments("--paused can't be used in a replay (--input, --frames, --capture): nobody would resume it");
        if (!hostOptions().recordPath.empty() && !hostOptions().step)
            failArguments("--record writes your own play: it can't be used in a replay");
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy"); // frames run faster than sound plays
    }

    static UdpLink link; // local wireless between games on this PC
    LocalPlay::console().useLink(&link, platform::gameName);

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
    if (start.empty() && names.empty())
        app::run(""); // a game with no scenes yet: empty screens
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

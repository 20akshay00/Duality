#include "duality/pc_tools/pc_tools.h"

#include "duality/app.h"
#include "duality/asset_pipeline/navigation/navigation_baker.h"
#include "duality/audio/audio.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/pc_tools/collision_shape_overlay.h"
#include "duality/pc_tools/monitor/effect_log.h"
#include "duality/pc_tools/monitor/monitor_window.h"
#include "duality/pc_tools/node_values.h"
#include "duality/pc_tools/remote_answers.h"
#include "duality/pc_tools/remote_link.h"
#include "duality/pc_tools/scene_files.h"
#include "duality/pc_tools/step_session.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/platform/pc/host_options.h"
#include "duality/platform/pc/pc_tool_hooks.h"

#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr int SCREEN_W = DisplayEmulator::WIDTH, SCREEN_H = DisplayEmulator::HEIGHT;

struct ToolState
{
    SDL_Window *gameWindow = nullptr;
    bool showShapes = false; // F2
    MonitorWindow monitor;   // F4
    EffectLog effects;
};

ToolState &tools()
{
    static ToolState t; // constructed on first use, after main() has started
    return t;
}

// Messages over the main engine's picture: scene-file errors (until fixed) and a short
// "reloaded ..." notice.
void drawSceneFileMessages(uint32_t *top)
{
    constexpr uint32_t WHITE = 0xFFFFFFFFu, RED = 0xFF8C1C1Cu, GREEN = 0xFF1C6E2Eu;
    constexpr int COLS = DisplayEmulator::TEXT_COLS, ROWS = DisplayEmulator::TEXT_ROWS;

    std::vector<std::string> errors = scene_files::errors();
    if (!errors.empty())
    {
        int row = 0;
        DisplayEmulator::drawText(top, row++, 0, "SCENE FILE ERRORS - fix & save   ", WHITE, RED);
        for (const std::string &e : errors)
            for (size_t i = 0; i < e.size() && row < ROWS; i += COLS) // wrap long messages
            {
                std::string line = e.substr(i, COLS);
                line.resize(COLS, ' ');
                DisplayEmulator::drawText(top, row++, 0, line.c_str(), WHITE, RED);
            }
        return;
    }
    std::string notice = scene_files::notice();
    if (!notice.empty())
        DisplayEmulator::drawText(top, 0, 0, (" " + notice + " ").c_str(), WHITE, GREEN);
}

// The sprites the resource monitor has selected (a node, or every sprite using a
// texture), outlined in the monitor's selection colour. Only pointers the
// renderer handed out this frame are dereferenced.
void drawSelection(uint32_t *screens[2], const DisplayState &state, const OamOwners &owners,
                   const MonitorSelection &selection)
{
    if (selection.empty())
        return;
    constexpr uint32_t PINK = 0xFFFF74B0u; // the identity's selection colour (top-screen pink)
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < state[Engine(s)].spriteCount; i++)
        {
            const OamOwner &owner = owners.entries[s][i];
            if (!owner.node || (owner.node != selection.node && owner.texture != selection.owner))
                continue;
            const OamEntry &e = state[Engine(s)].sprites[i];
            const int w = e.doubleSize ? 2 * e.width : e.width, h = e.doubleSize ? 2 * e.height : e.height;
            auto plot = [&](int x, int y) {
                if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H)
                    screens[s][y * SCREEN_W + x] = PINK;
            };
            for (int x = e.x - 1; x <= e.x + w; x++)
            {
                plot(x, e.y - 1);
                plot(x, e.y + h);
            }
            for (int y = e.y - 1; y <= e.y + h; y++)
            {
                plot(e.x - 1, y);
                plot(e.x + w, y);
            }
        }
}

void started(SDL_Window *window)
{
    ToolState &t = tools();
    t.gameWindow = window;
    t.showShapes = hostOptions().showShapes;
    if (hostOptions().openMonitor)
        t.monitor.toggle(window); // beside the game window, as F4 opens it
}

bool handleEvent(const SDL_Event &event, bool paused)
{
    ToolState &t = tools();
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode == SDL_SCANCODE_F4)
    {
        t.monitor.toggle(t.gameWindow); // from either window
        return true;
    }
    if (t.monitor.handleEvent(event))
        return true; // the monitor's window: not the game's input
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
    {
        if (event.key.scancode == SDL_SCANCODE_F2)
            t.showShapes = !t.showShapes; // drawn from the next frame
        if (event.key.scancode == SDL_SCANCODE_F5 && !paused)
        {
            pausing::reset();             // restarted from its pause menu, it runs again
            scene_files::reloadCurrent(); // restart the running scene (re-reading its file)
        }
    }
    return false;
}

void drawOver(uint32_t *screens[2], const DisplayState &state)
{
    ToolState &t = tools();
    if (t.showShapes)
        drawCollisionShapes(screens);
    drawSelection(screens, state, t.monitor.oamOwners(), t.monitor.selection());
    drawSceneFileMessages(screens[0]);
}

void frameShown(const DisplayEmulator &engine, const DisplayState &state, uint32_t displayMicros)
{
    tools().monitor.frame(engine, state, displayMicros); // counters every frame; panels while open
}

// An effect's sound entry (by Maxmod's ID) and its length at this rate (1024: as recorded;
// higher: faster, so shorter).
void effectStarted(int id, int rate, int handle)
{
    const SoundBankData *bank = audio::bank();
    if (!bank)
        return;
    for (int i = 0; i < bank->count; i++)
    {
        const SoundEntry &e = bank->entries[i];
        if (e.kind == SoundKind::Effect && e.id == id)
        {
            const int frames = int((int64_t(e.frames) * 1024 + rate - 1) / rate);
            tools().effects.record(e, frames, handle, audio::frame());
            return;
        }
    }
}

void effectStopped(int handle) { tools().effects.stop(handle); }

void answerEditor()
{
    remote_link::answerRequests();
    // A minimised window's place is off the desktop: the last one it had is kept.
    static std::array<int, 4> window{};
    if (SDL_Window *w = tools().gameWindow; w && !(SDL_GetWindowFlags(w) & SDL_WINDOW_MINIMIZED))
    {
        SDL_GetWindowPosition(w, &window[0], &window[1]);
        SDL_GetWindowSize(w, &window[2], &window[3]);
    }
    remote_link::reportPlace(remote_answers::place(scene_files::running(), window));
}

void quitting()
{
    // Unload the scene first, while the platform is alive: sprites release their
    // textures into the sprite engine. Left to std::exit, the scene tree (a global
    // created before main) would be destroyed after the platform's host (a function-local
    // static created later), and the releases would reach a destroyed engine.
    // --print first, while the scene is there: from the main engine's tree, else the sub's.
    for (const std::string &request : hostOptions().prints)
    {
        const Node *root = app::stage().tree(Engine::Main).root();
        const Node *sub = app::stage().tree(Engine::Sub).root();
        const std::string path = request.substr(0, request.rfind(':'));
        if (!root || (sub && path != "." && !root->findNode(path.c_str())))
            root = sub;
        std::printf("%s\n", root ? node_values::describe(*root, request).c_str() : (request + ": no scene").c_str());
    }
    std::fflush(stdout);
    app::stage().unload();
    tools().monitor.shutdown(); // ImGui and its window, while SDL is still up
}

} // namespace

namespace pc_tools {

void install()
{
    PcToolHooks &h = pcToolHooks();
    h.started = started;
    h.handleEvent = handleEvent;
    h.pollFiles = scene_files::poll;
    h.drawOver = drawOver;
    h.frameShown = frameShown;
    h.effectStarted = effectStarted;
    h.effectStopped = effectStopped;
    h.quitting = quitting;
    h.nextStep = step_session::next;
    if (hostOptions().remote)
    {
        remote_link::start();
        h.answerEditor = answerEditor;
    }
    // Scenes are converted here as the game runs, so no navigation bake is compiled in: bake on the spot.
    NavigationRegion3D::bakeMissing = bakeLive;
}

const EffectLog &effectLog() { return tools().effects; }

} // namespace pc_tools

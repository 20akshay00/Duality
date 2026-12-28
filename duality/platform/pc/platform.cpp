// PC implementation of the platform interface: an SDL3 window imitating the DS.
// Design and walkthrough: docs/learning/pc-host.html.
//
//   drawing   DisplayEmulator (display_emulator.h) turns each DisplayState into two
//             256x192 images exactly as the DS sprite hardware would; SDL shows them
//   input     keyboard -> buttons, left mouse button on the bottom screen -> stylus
//   timing    one frame per 1/59.83 s from a high-resolution clock (the DS's VBlank rate)
//   lid       F3 closes and opens a simulated lid (os.h: onLidClosed, sleep, onLidOpened)
//   power     F8 presses the DSi's power button (node.h: onPowerButton), then the host quits
//   pause     F6 pauses, F7 steps one frame
//   replay    --input: an input script replaces the keyboard and mouse; --frames, --capture,
//             --record (host_options.h, input_script/)
//   tools     the resource monitor (F4), scene-file reloading (F5) and collision shapes (F2)
//             live in duality/pc_tools, above the node tree; this file calls them through
//             pc_tool_hooks.h
//
// Only platform/pc includes SDL; the DS build, the tests and the converter skip
// this folder (except ds_display/ and ds_sound/, which are SDL-free).

#include "duality/platform/platform.h"

#include "duality/core/assert.h"
#include "duality/core/input/input_script.h"
#include "duality/platform/pc/ds_display/display_emulator.h"
#include "duality/platform/pc/dsi_link_stand_in.h"
#include "duality/platform/pc/host_options.h"
#include "duality/platform/pc/input_script/input_recorder.h"
#include "duality/platform/pc/screen_capture.h"
#include "duality/platform/pc/local_link/udp_link.h"
#include "duality/platform/pc/pc_audio.h"
#include "duality/platform/pc/pc_console.h"
#include "duality/platform/pc/pc_tool_hooks.h"
#include "duality/platform/unlaunch_autoload.h"

#include "third_party/lodepng/lodepng.h"

#include <SDL3/SDL.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using input::Button;

HostOptions &hostOptions()
{
    static HostOptions options;
    return options;
}

PcToolHooks &pcToolHooks()
{
    static PcToolHooks hooks;
    return hooks;
}

namespace {

constexpr int SCREEN_W = DisplayEmulator::WIDTH, SCREEN_H = DisplayEmulator::HEIGHT;
constexpr int GAP = 8;                         // logical pixels drawn between the screens
constexpr int VIEW_H = 2 * SCREEN_H + GAP;     // the window's logical height
constexpr uint64_t FRAME_NS = 16'715'280;      // 1 / 59.8261 Hz, the DS refresh rate
constexpr int DEFAULT_SCALE = 3;

struct HostState
{
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *screens[2] = {};
    DisplayEmulator engine;
    std::vector<uint32_t> pixels[2] = {std::vector<uint32_t>(SCREEN_W * SCREEN_H),
                                       std::vector<uint32_t>(SCREEN_W * SCREEN_H)};
    uint64_t nextFrame = 0;  // when the next frame is due (ns)
    uint64_t frameStart = 0; // when this frame's work began (ns)
    bool paused = false;     // F6 (F7 steps one frame)
    bool pauseAfterFrame = false; // --paused: pause once the first frame is shown
    bool lidClosed = false;  // F3
    bool powerPressed = false; // F8
    bool mainOnBottom = false; // the last frame's DisplayState::mainOnBottom

    // Replays and recordings (host_options.h). Frames are numbered as input scripts count them:
    // `frame` is the number of the frame whose input is read next.
    int frame = 0;
    InputScript script;                      // --input, or the step under way (--step)
    int lastFrame = -1;                      // a replay ends, or a step is done, once this frame is shown
    bool replayDone = false;                 // ... and quits when the next frame would begin
    std::unique_ptr<InputRecorder> recorder; // --record
};

HostState &host()
{
    static HostState h; // constructed on first use, after main() has started
    return h;
}

const ScreenLayout LAYOUT{};

int startScale()
{
    const int s = hostOptions().scale;
    return s >= 1 && s <= 4 ? s : DEFAULT_SCALE;
}

// The window as it is now: both screens' textures, letterboxed.
void drawWindow()
{
    HostState &h = host();
    SDL_SetRenderDrawColor(h.renderer, 24, 24, 28, 255); // the gap and any letterboxing
    SDL_RenderClear(h.renderer);
    // The backlight (platform::setBacklight): 0 off, 1-5 dimmer to full.
    static const uint8_t BACKLIGHT[6] = {0, 110, 150, 190, 225, 255};
    const uint8_t light = BACKLIGHT[pcConsole().backlight];
    for (SDL_Texture *t : h.screens)
        SDL_SetTextureColorMod(t, light, light, light);
    const SDL_FRect top{0, 0, SCREEN_W, SCREEN_H}, bottom{0, SCREEN_H + GAP, SCREEN_W, SCREEN_H};
    // screens[0] is the main engine's picture: on the bottom after a swap (scene_stage.h).
    SDL_RenderTexture(h.renderer, h.screens[0], nullptr, h.mainOnBottom ? &bottom : &top);
    SDL_RenderTexture(h.renderer, h.screens[1], nullptr, h.mainOnBottom ? &top : &bottom);
    SDL_RenderPresent(h.renderer);
}

[[noreturn]] void quit()
{
    if (host().recorder)
    {
        std::ofstream(hostOptions().recordPath, std::ios::binary) << host().recorder->text();
        std::printf("duality: recorded %d frames to %s\n", host().frame, hostOptions().recordPath.c_str());
    }
    // The scene is unloaded there (pc_tools.cpp), while the platform is alive.
    if (pcToolHooks().quitting)
        pcToolHooks().quitting();
    SDL_Quit();
    std::exit(0);
}

void setScale(int scale) { SDL_SetWindowSize(host().window, SCREEN_W * scale, VIEW_H * scale); }

// Reads --input's script and works out the last frame. A bad script stops here, before a window opens.
void startReplay()
{
    HostState &h = host();
    const HostOptions &o = hostOptions();
    if (o.step)
        return; // each step brings its own script and last frame (pollInput)
    if (!o.inputPath.empty())
    {
        std::ifstream file(o.inputPath, std::ios::binary);
        if (!file)
        {
            std::fprintf(stderr, "duality: can't read the input script %s\n", o.inputPath.c_str());
            std::exit(1);
        }
        std::stringstream text;
        text << file.rdbuf();
        std::vector<std::string> errors;
        if (!InputScript::parse(text.str(), h.script, errors))
        {
            for (const std::string &e : errors)
                std::fprintf(stderr, "%s: %s\n", o.inputPath.c_str(), e.c_str());
            std::exit(1);
        }
    }
    h.lastFrame = o.frames - 1;
    if (o.frames == 0)
    {
        h.lastFrame = h.script.lastFrame();
        for (int f : o.captureFrames)
            h.lastFrame = f > h.lastFrame ? f : h.lastFrame;
        h.lastFrame = h.lastFrame < 0 ? 0 : h.lastFrame;
    }
    for (int f : o.captureFrames)
        if (f > h.lastFrame)
        {
            std::fprintf(stderr, "--capture %d: the replay's last frame is %d (--frames %d, counted from 0)\n", f,
                         h.lastFrame, o.frames);
            std::exit(1);
        }
}

void saveCapture(int frame)
{
    const std::string path = hostOptions().capturePath + "-" + std::to_string(frame) + ".png";
    if (const std::string problem = pc_host::saveScreens(path); !problem.empty())
        std::fprintf(stderr, "duality: %s\n", problem.c_str());
    else
        std::printf("duality: frame %d saved to %s\n", frame, path.c_str());
}

} // namespace

std::string pc_host::saveScreens(const std::string &path)
{
    HostState &h = host();
    const std::vector<uint32_t> &top = h.pixels[h.mainOnBottom ? 1 : 0], &bottom = h.pixels[h.mainOnBottom ? 0 : 1];
    std::vector<unsigned char> rgba(size_t(SCREEN_W) * SCREEN_H * 2 * 4);
    for (size_t i = 0; i < top.size() + bottom.size(); i++)
    {
        const uint32_t argb = i < top.size() ? top[i] : bottom[i - top.size()];
        rgba[i * 4 + 0] = uint8_t(argb >> 16);
        rgba[i * 4 + 1] = uint8_t(argb >> 8);
        rgba[i * 4 + 2] = uint8_t(argb);
        rgba[i * 4 + 3] = 255;
    }
    const std::filesystem::path folder = std::filesystem::path(path).parent_path();
    std::error_code ignored;
    if (!folder.empty())
        std::filesystem::create_directories(folder, ignored);
    if (const unsigned error = lodepng::encode(path, rgba, SCREEN_W, SCREEN_H * 2))
        return "can't write " + path + " (" + lodepng_error_text(error) + ")";
    return "";
}

namespace {

// Keyboard layout of common DS emulators.
struct KeyMap
{
    SDL_Scancode key;
    Button button;
};
const KeyMap KEYS[] = {
    {SDL_SCANCODE_X, Button::A},         {SDL_SCANCODE_Z, Button::B},
    {SDL_SCANCODE_S, Button::X},         {SDL_SCANCODE_A, Button::Y},
    {SDL_SCANCODE_Q, Button::L},         {SDL_SCANCODE_W, Button::R},
    {SDL_SCANCODE_RETURN, Button::Start}, {SDL_SCANCODE_RSHIFT, Button::Select},
    {SDL_SCANCODE_LSHIFT, Button::Select}, {SDL_SCANCODE_UP, Button::Up},
    {SDL_SCANCODE_DOWN, Button::Down},   {SDL_SCANCODE_LEFT, Button::Left},
    {SDL_SCANCODE_RIGHT, Button::Right},
};

} // namespace

namespace platform {

// The PC host has no other programs to start: it says which one, as the DS would start it, and quits.
const char *startProgram(const char *path)
{
    std::printf("duality: start program sd:/%s (the PC host quits instead)\n", path);
    std::fflush(stdout);
    quit();
}

// The path is in the block as UTF-16 from byte 0x38 (unlaunch_autoload.h).
const char *rebootWithAutoload(const uint8_t *block)
{
    std::printf("duality: restart into ");
    for (int at = 0x38; at < UNLAUNCH_AUTOLOAD_SIZE && block[at] != 0; at += 2)
        std::putchar(block[at]);
    std::printf(" (the PC host quits instead)\n");
    std::fflush(stdout);
    quit();
}

// The title's region letter is the block's byte 0x08 (dsi_launcher_param.h).
const char *rebootWithLauncherParam(const uint8_t *block)
{
    std::printf("duality: restart into System Settings, region %c (the PC host quits instead)\n",
                char(block[0x08]));
    std::fflush(stdout);
    quit();
}

namespace {
bool pcWirelessOn = true;
}

const char *readWirelessOn(bool &on)
{
    on = pcWirelessOn;
    return nullptr;
}

const char *setWirelessOn(bool on)
{
    pcWirelessOn = on;
    std::printf("duality: wireless %s\n", on ? "on" : "off");
    std::fflush(stdout);
    return nullptr;
}

bool replaying() { return hostOptions().replaying(); }

void init()
{
    HostState &h = host();
    pc_host::startDsiLinkStandIn();
    DL_ASSERT(SDL_Init(SDL_INIT_VIDEO), "SDL_Init failed: %s", SDL_GetError());
    const int player = hostOptions().player;
    const std::string title =
        std::string(gameName) + (player > 0 ? ", player " + std::to_string(player) : "") + " (duality PC host)";
    h.pauseAfterFrame = hostOptions().startPaused;
    if (hostOptions().replaying())
        startReplay();
    if (!hostOptions().recordPath.empty())
        h.recorder = std::make_unique<InputRecorder>(int(input::micThreshold().raw()));
    // A replay never takes the keyboard from the desktop: hidden, or shown without focus (--show).
    // A restarted game (--window) opens hidden, takes its old place, then shows without the keyboard.
    const bool placed = hostOptions().window && !hostOptions().replaying();
    if (placed)
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE |
                                        (hostOptions().headless() || placed ? SDL_WINDOW_HIDDEN : 0) |
                                        (hostOptions().replaying() ? SDL_WINDOW_NOT_FOCUSABLE : 0);
    DL_ASSERT(SDL_CreateWindowAndRenderer(title.c_str(), SCREEN_W * startScale(),
                                          VIEW_H * startScale(), windowFlags, &h.window, &h.renderer),
              "can't open a window: %s", SDL_GetError());
    if (placed)
    {
        const auto [x, y, width, height] = *hostOptions().window;
        SDL_SetWindowSize(h.window, width, height);
        SDL_SetWindowPosition(h.window, x, y);
    }

    // Two games side by side: 1 left of the screen's middle, 2 right of it.
    SDL_Rect desktop;
    if (player > 0 && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &desktop))
    {
        constexpr int HALF_GAP = 8;
        int width = 0, height = 0;
        SDL_GetWindowSize(h.window, &width, &height); // --window may have set another than the scale's
        const int middle = desktop.x + desktop.w / 2;
        const int x = player % 2 == 1 ? middle - HALF_GAP - width : middle + HALF_GAP;
        SDL_SetWindowPosition(h.window, x, desktop.y + std::max(0, (desktop.h - height) / 2));
    }
    if (placed)
        SDL_ShowWindow(h.window);

    // Change the picture between two of the PC monitor's, or what moves fast is cut in two (tearing).
    // finishFrame() still sets the game's speed, so a monitor slower than the DS is not waited for: that
    // would slow the game down. A hidden window waits for nothing.
    const SDL_DisplayMode *monitor = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(h.window));
    if (!hostOptions().headless() && monitor && monitor->refresh_rate >= 59.0f &&
        !SDL_SetRenderVSync(h.renderer, 1))
        SDL_Log("duality: no VSync (%s); fast motion may tear", SDL_GetError());

    // Draw in DS pixels; SDL scales by whole numbers and maps the mouse back.
    SDL_SetRenderLogicalPresentation(h.renderer, SCREEN_W, VIEW_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    for (SDL_Texture *&t : h.screens)
    {
        t = SDL_CreateTexture(h.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        DL_ASSERT(t, "SDL_CreateTexture failed: %s", SDL_GetError());
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST); // sharp pixels
    }
    if (pcToolHooks().started)
        pcToolHooks().started(h.window);
    h.nextFrame = h.frameStart = SDL_GetTicksNS();
}

const ScreenLayout &screenLayout() { return LAYOUT; }

// F6 / F7: the game stops between frames, its last frame shown with a banner, until F6
// (resume) or F7 (one more frame). The sound pauses with it.
static void waitWhilePaused()
{
    HostState &h = host();
    std::vector<uint32_t> top = h.pixels[0];
    DisplayEmulator::drawText(top.data(), DisplayEmulator::TEXT_ROWS - 1, 0, " PAUSED   F6 resume   F7 step    ",
                              0xFFFFFFFFu, 0xFF3A3346u);
    SDL_UpdateTexture(h.screens[0], nullptr, top.data(), SCREEN_W * int(sizeof(uint32_t)));
    drawWindow();
    pc_audio::setPaused(true);
    bool step = false;
    while (h.paused && !step)
    {
        if (pcToolHooks().answerEditor)
            pcToolHooks().answerEditor(); // the editor's Remote tree still reads a paused game
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, 100))
        {
            drawWindow(); // after a resize or an uncovered window
            continue;
        }
        if (event.type == SDL_EVENT_QUIT)
            quit();
        if (pcToolHooks().handleEvent && pcToolHooks().handleEvent(event, true))
            continue;
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            quit();
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            const SDL_Scancode key = event.key.scancode;
            if (key == SDL_SCANCODE_ESCAPE)
                quit();
            if (key == SDL_SCANCODE_F6)
                h.paused = false;
            if (key == SDL_SCANCODE_F7)
                step = true;
            if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_4)
                setScale(1 + int(key - SDL_SCANCODE_1));
        }
        drawWindow();
    }
    pc_audio::setPaused(false);
    h.nextFrame = h.frameStart = SDL_GetTicksNS(); // count frames from now, not from before
}

void pollInput(input::RawInput &raw)
{
    HostState &h = host();
    if (h.replayDone)
        quit();
    if (hostOptions().step && h.frame > h.lastFrame && !pcToolHooks().nextStep(h.frame, h.script, h.lastFrame))
        quit();
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_EVENT_QUIT)
            quit();
        if (pcToolHooks().handleEvent && pcToolHooks().handleEvent(event, false))
            continue; // the monitor's window, F4: not the game's input
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            quit(); // the game's window (the monitor's alone would leave SDL_EVENT_QUIT unsent)
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            if (event.key.scancode == SDL_SCANCODE_ESCAPE)
                quit();
            if (event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_4)
                setScale(1 + int(event.key.scancode - SDL_SCANCODE_1));
            if (event.key.scancode == SDL_SCANCODE_F3)
                h.lidClosed = !h.lidClosed;
            if (event.key.scancode == SDL_SCANCODE_F8)
                h.powerPressed = true;
            if (event.key.scancode == SDL_SCANCODE_F6 || event.key.scancode == SDL_SCANCODE_F7)
                h.paused = true; // F7 while running pauses too; while paused it steps
        }
    }
    if (h.paused)
        waitWhilePaused(); // returns on F6 (resumed) or F7 (one frame, then paused again)
    if (pcToolHooks().pollFiles)
        pcToolHooks().pollFiles(); // saved scene files reload (at the end of this frame)
    if (pcToolHooks().answerEditor)
        pcToolHooks().answerEditor();

    if (hostOptions().scripted())
    {
        h.script.apply(h.frame++, raw);
        h.lidClosed = raw.lidClosed;
        if (h.recorder) // a stepped game's
            h.recorder->add(raw);
        return;
    }

    // Buttons and the stylus only while the game's window has the keyboard / mouse
    // (not while typing or clicking in the monitor).
    const bool *keys = SDL_GetKeyboardState(nullptr);
    raw.buttons = 0;
    raw.micLevel = pollMicrophone(SDL_GetKeyboardFocus() == h.window && keys[SDL_SCANCODE_M]); // M: a blow
    if (SDL_GetKeyboardFocus() == h.window)
        for (const KeyMap &k : KEYS)
            if (keys[k.key])
                raw.buttons |= uint32_t(k.button);

    // The stylus: left button held over the bottom screen.
    float wx, wy, x, y;
    SDL_MouseButtonFlags mouse = SDL_GetMouseState(&wx, &wy);
    SDL_RenderCoordinatesFromWindow(h.renderer, wx, wy, &x, &y); // window -> DS pixels
    y -= SCREEN_H + GAP;
    raw.lidClosed = h.lidClosed;
    raw.powerPressed = h.powerPressed;
    raw.touching = !h.lidClosed && SDL_GetMouseFocus() == h.window && (mouse & SDL_BUTTON_LMASK) && x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H;
    if (raw.touching)
    {
        raw.touchX = int(x);
        raw.touchY = int(y);
    }
    if (h.recorder)
        h.recorder->add(raw);
    h.frame++;
}

TileHandle uploadTiles(Engine screen, const uint8_t *tiles, int width, int height, SpriteFormat format,
                       int frames)
{
    return host().engine.upload(screen, tiles, width, height, format, frames);
}

void freeTiles(Engine screen, TileHandle tiles) { host().engine.free(screen, tiles); }
void setScreenPlan(Engine screen, const ScreenPlan &plan) { host().engine.setPlan(screen, plan); }
void setVramRecipe(const VramRecipe &recipe) { host().engine.setRecipe(recipe); }
TileHandle reserveSpriteBlocks(Engine screen, int blocks) { return host().engine.reserve(screen, blocks); }
void writeSpriteBlocks(Engine screen, TileHandle tiles, const uint8_t *data, int bytes)
{
    host().engine.write(screen, tiles, data, bytes);
}

void setSpritePalette(Engine screen, int first, const uint16_t *colors, int count)
{
    host().engine.setPalette(screen, first, colors, count);
}

void setSpriteExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    host().engine.setExtPalette(screen, palette, first, colors, count);
}

void setBackdrop(Engine screen, uint16_t color) { host().engine.setBackdrop(screen, color); }

void uploadBgTiles(Engine screen, BgLayer layer, int first, const uint8_t *tiles, int count)
{
    host().engine.uploadBgTiles(screen, layer, first, tiles, count);
}

void setBgPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    host().engine.setBgPalette(screen, palette, first, colors, count);
}

int uploadImageTiles(Engine screen, const uint8_t *tiles, int count)
{
    return host().engine.uploadImageTiles(screen, tiles, count);
}

void freeImageTiles(Engine screen, int first) { host().engine.freeImageTiles(screen, first); }
void writeImageTiles(Engine screen, int at, const uint8_t *tiles, int count)
{
    host().engine.writeImageTiles(screen, at, tiles, count);
}

void setBgExtPalette(Engine screen, int palette, int first, const uint16_t *colors, int count)
{
    host().engine.setBgExtPalette(screen, palette, first, colors, count);
}

void writeTextureMemory(int32_t offset, const void *data, int32_t bytes)
{
    host().engine.writeTextureMemory(offset, data, bytes);
}

void writeTexturePalette(int32_t offset, const uint16_t *colors, int count)
{
    host().engine.writeTexturePalette(offset, colors, count);
}

uint32_t ticks() { return uint32_t(SDL_GetTicksNS()); } // nanoseconds, low 32 bits

uint32_t ticksToMicros(uint32_t t) { return t / 1000u; }
uint32_t geometrySendTicks() { return 0; } // the PC runs the list at once (display_emulator)
void reportFrameSecond(int, int, uint32_t, uint32_t) {} // the DSi's Wi-Fi link only

ThreeDLoad threeDLoad()
{
    // The last frame's picture as the PC's model of the 3D engines saw it; no timing, so no
    // buffered lines and never an underflow.
    const DisplayEmulator &engine = host().engine;
    const PolygonList &kept = engine.geometry().polygons();
    ThreeDLoad load;
    load.polygons = kept.polygonCount;
    load.vertices = kept.vertexCount;
    load.busiestLine = engine.rendering().busiestLinePolygons();
    load.ramOverflow = kept.overflow;
    return load;
}

// Tests on a geometry engine of their own: the display's runs the frame's list at present, and the tests
// load the matrices they need (platform.h).
GxTestResults runGeometryTests(const uint32_t *words, int count)
{
    static GeometryEngine tester;
    return tester.runTests(words, count);
}

int frameTimePercent()
{
    // PC time, not DS time: says nothing about performance on the DS.
    return int((SDL_GetTicksNS() - host().frameStart) * 100 / FRAME_NS);
}

void powerButtonHandled()
{
    // A short press on a DSi goes back to the menu it was started from: the PC host has none.
    std::printf("duality: power button (F8): every node had onPowerButton(); the PC host quits\n");
    quit();
}

void sleepUntilLidOpens()
{
    // Like the DS asleep: both screens dark, no sound, nothing runs, until F3.
    HostState &h = host();
    if (hostOptions().scripted())
    {
        // A replay sleeps through the script's frames with the lid shut (no frame is shown).
        while (h.script.lidClosedAt(h.frame) && h.frame <= h.lastFrame)
        {
            input::RawInput raw;
            h.script.apply(h.frame++, raw);
            if (h.recorder)
                h.recorder->add(raw);
        }
        h.lidClosed = false;
        h.replayDone = h.frame > h.lastFrame && !hostOptions().step;
        return;
    }
    pc_audio::setPaused(true);
    while (h.lidClosed)
    {
        SDL_SetRenderDrawColor(h.renderer, 0, 0, 0, 255);
        SDL_RenderClear(h.renderer);
        SDL_RenderPresent(h.renderer);
        SDL_Event event;
        if (!SDL_WaitEvent(&event))
            continue;
        if (event.type == SDL_EVENT_QUIT ||
            (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE))
            quit();
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode == SDL_SCANCODE_F3)
            h.lidClosed = false;
    }
    pc_audio::setPaused(false);
    h.nextFrame = h.frameStart = SDL_GetTicksNS(); // count frames from now, not from before
}

namespace {
uint32_t presents = 0; // the PC host waits for each frame: one VBlank per present
} // namespace

uint32_t vblankCount() { return presents; }

int batteryLevel()
{
    const PcConsole &c = pcConsole();
    if (c.batteryOverride >= 0)
        return c.batteryOverride | (c.chargingOverride ? 0x80 : 0);
    int percent = -1;
    switch (SDL_GetPowerInfo(nullptr, &percent))
    {
    case SDL_POWERSTATE_ON_BATTERY: return percent >= 0 ? percent * 15 / 100 : 15;
    case SDL_POWERSTATE_CHARGING: return (percent >= 0 ? percent * 15 / 100 : 15) | 0x80;
    default: return 15 | 0x80; // no battery (a desktop), or charged: plugged in
    }
}

int setBacklight(int level)
{
    pcConsole().backlight = level < 0 ? 0 : level > 5 ? 5 : level;
    return pcConsole().backlight;
}

namespace {
void finishFrame(); // below
const DisplayState *lastShown = nullptr; // the last present()'s, for presentIdle's monitor update
} // namespace

void present(const DisplayState &state)
{
    lastShown = &state;
    presents++;
    pc_host::stepDsiLinkStandIn();
    HostState &h = host();
    for (Engine s : {Engine::Main, Engine::Sub})
    {
        const BgTileUpload &u = state[s].labelTiles; // label strips drawn this frame
        if (u.count > 0)
            h.engine.uploadBgTiles(s, BgLayer::Labels, u.first, u.source, u.count);
    }
    h.engine.commitFrame(state); // the DS's VBlank: queued VRAM rewrites, waiting frees (G11)
    const uint64_t displayStart = SDL_GetTicksNS();
    h.engine.updateEcho(state[Engine::Main].effects.echo);
    h.engine.runGeometry(state.threeD);
    h.engine.render(state, h.pixels[0].data(), h.pixels[1].data());
    h.mainOnBottom = state.mainOnBottom;
    const uint32_t displayMicros = uint32_t((SDL_GetTicksNS() - displayStart) / 1000);
    uint32_t *screens[2] = {h.pixels[0].data(), h.pixels[1].data()};
    if (pcToolHooks().drawOver)
        pcToolHooks().drawOver(screens, state);
    for (int i = 0; i < 2; i++)
        SDL_UpdateTexture(h.screens[i], nullptr, h.pixels[i].data(), SCREEN_W * int(sizeof(uint32_t)));

    drawWindow();
    if (h.pauseAfterFrame)
    {
        h.pauseAfterFrame = false;
        h.paused = true; // the next pollInput waits
    }
    if (pcToolHooks().frameShown)
        pcToolHooks().frameShown(h.engine, state, displayMicros);
    finishFrame();
}

void presentIdle()
{
    // The DS shows the same picture again: the pixels of the last present() are still the screens'.
    presents++;
    pc_host::stepDsiLinkStandIn();
    drawWindow();
    if (pcToolHooks().frameShown && lastShown) // the monitor goes on (its Time tab shows the idle frame)
        pcToolHooks().frameShown(host().engine, *lastShown, 0);
    finishFrame();
}

bool needsEveryFrame() { return host().engine.vram().capture.mainBank >= 0; }

namespace {

// The end of a shown frame, run or idle: replay captures and the wait for the next frame.
void finishFrame()
{
    HostState &h = host();
    pc_audio::frameShown();
    if (hostOptions().replaying() && !hostOptions().step)
    {
        const int shown = h.frame - 1;
        for (int f : hostOptions().captureFrames)
            if (f == shown)
                saveCapture(shown);
        if (shown >= h.lastFrame)
        {
            std::printf("duality: replay finished after %d frames\n", shown + 1);
            h.replayDone = true;
        }
    }
    // A game played with another program on this PC keeps the DS's speed: they wait for each other.
    if (hostOptions().headless() && !UdpLink::anyOpen())
    {
        h.frameStart = h.nextFrame = SDL_GetTicksNS(); // nobody watching: no waiting for the next frame
        return;
    }

    // Wait for the next frame, like waiting for VBlank. If we've fallen far
    // behind (a breakpoint, a dragged window), start counting again rather than
    // racing to catch up: the DS repeats frames, it never skips ahead.
    h.nextFrame += FRAME_NS;
    uint64_t now = SDL_GetTicksNS();
    if (now < h.nextFrame)
        SDL_DelayPrecise(h.nextFrame - now);
    else if (now - h.nextFrame > 4 * FRAME_NS)
        h.nextFrame = now;
    h.frameStart = SDL_GetTicksNS();
}

} // namespace

} // namespace platform

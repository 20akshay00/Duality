// PC implementation of the platform interface: an SDL3 window imitating the DS.
// Design and walkthrough: docs/pc-host.html.
//
//   drawing   DisplayEmulator (display_emulator.h) turns each DisplayState into two
//             256x192 images exactly as the DS sprite hardware would; SDL shows them
//   input     keyboard -> buttons, left mouse button on the bottom screen -> stylus
//   timing    one frame per 1/59.83 s from a high-resolution clock (the DS's VBlank rate)
//   scenes    scene files are watched and reloaded (scene_files.h); F5 restarts the
//             running scene; problems are drawn over the top screen
//   shapes    F2 shows collision shapes (green; yellow while overlapping)
//   lid       F3 closes and opens a simulated lid (os.h: onPaused, sleep, onResumed)
//   monitor   F4 opens the resource monitor beside the game (monitor/monitor_window.h)
//
// Only platform/pc includes SDL; the DS build, the tests and the converter skip
// this folder.

#include "duality/platform/platform.h"

#include "duality/app.h"
#include "duality/nodes/2d/area2d.h"
#include "duality/nodes/2d/camera2d.h"

#include "duality/core/assert.h"
#include "duality/platform/pc/scene_files.h"
#include "duality/platform/pc/display_emulator.h"
#include "duality/platform/pc/dsi_link_stand_in.h"
#include "duality/platform/pc/pc_console.h"
#include "duality/platform/pc/pc_audio.h"
#include "duality/platform/pc/monitor/monitor_window.h"
#include "duality/nodes/tree/scene_stage.h"
#include "duality/nodes/2d/sprite2d.h"

#include "duality/platform/pc/host_options.h"

#include <SDL3/SDL.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using input::Button;

HostOptions &hostOptions()
{
    static HostOptions options;
    return options;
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
    bool showShapes = false; // F2
    bool paused = false;     // F6 (F7 steps one frame)
    bool pauseAfterFrame = false; // --paused: pause once the first frame is shown
    bool lidClosed = false;  // F3
    MonitorWindow monitor;   // F4
    bool mainOnBottom = false; // the last frame's DisplayState::mainOnBottom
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
    // Unload the scene first, while the platform is alive: sprites release their
    // textures into the sprite engine. Left to std::exit, the scene tree (a global
    // created before main) would be destroyed after the host (a function-local
    // static created later), and the releases would reach a destroyed engine.
    app::stage().unload();
    host().monitor.shutdown(); // ImGui and its window, while SDL is still up
    SDL_Quit();
    std::exit(0);
}

void setScale(int scale) { SDL_SetWindowSize(host().window, SCREEN_W * scale, VIEW_H * scale); }

// PC-only messages over the top screen: scene-file errors (until fixed) and a
// short "reloaded ..." notice.
void drawOverlay(uint32_t *top)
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

// F2: collision shapes over the game, in screen pixels (PC only, like the overlay):
// every collision object, and the tile collision shapes of tile map layers.
void drawShapesOf(const SceneTree &tree, uint32_t *screens[2])
{
    constexpr uint32_t CLEAR_COLOUR = 0xFF40E070u, OVERLAP_COLOUR = 0xFFFFE040u, TILE_COLOUR = 0xFF40C0FFu;
    const PhysicsServer &world = tree.physics();
    const ScreenLayout layout = tree.layoutFor(LAYOUT); // a Single scene's world is its own
    for (int s = 0; s < 2; s++)
    {
        if (!includes(tree.drawnScreens(), Engine(s)))
            continue;
        // The screen's view: its camera's, or the fixed layout's.
        const Camera2D *camera = tree.cameraFor(Engine(s));
        const Vector2 origin = camera ? camera->viewOrigin(Engine(s), layout) : Vector2{0, layout.worldTop[s]};
        const int left = origin.x.roundToInt(), top = origin.y.roundToInt();
        uint32_t colour = CLEAR_COLOUR;
        auto plot = [&](int x, int y) {
            x -= left;
            y -= top;
            if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H)
                screens[s][y * SCREEN_W + x] = colour;
        };
        auto circle = [&](int cx, int cy, int r) {
            // Midpoint circle: one octant computed, mirrored eight ways.
            int x = r, y = 0, err = 1 - r;
            while (x >= y)
            {
                for (int sx : {-1, 1})
                    for (int sy : {-1, 1})
                    {
                        plot(cx + sx * x, cy + sy * y);
                        plot(cx + sx * y, cy + sy * x);
                    }
                y++;
                err += err < 0 ? 2 * y + 1 : 2 * (y - --x) + 1;
            }
        };
        auto line = [&](Vector2 a, Vector2 b) {
            const int x0 = a.x.roundToInt(), y0 = a.y.roundToInt(), x1 = b.x.roundToInt(), y1 = b.y.roundToInt();
            const int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
            for (int k = 0; k <= steps; k++)
                plot(x0 + (steps ? (x1 - x0) * k / steps : 0), y0 + (steps ? (y1 - y0) * k / steps : 0));
        };
        // A convex outline grown by a radius: its edges (pushed out by the radius
        // for capsules: drawn as the edges and a circle at each point).
        auto outline = [&](const Vector2 *points, int count, fx12 radius) {
            if (count == 1)
                return circle(points[0].x.roundToInt(), points[0].y.roundToInt(), radius.roundToInt());
            for (int i = 0; i < count; i++)
                line(points[i], points[(i + 1) % count]);
            if (radius > 0)
                for (int i = 0; i < count; i++)
                    circle(points[i].x.roundToInt(), points[i].y.roundToInt(), radius.roundToInt());
        };

        for (const CollisionObject2D *o = world.first(); o; o = o->nextInWorld())
        {
            const CollisionObject2D::WorldShape &w = o->worldShape();
            colour = world.isOverlapping(*o) ? OVERLAP_COLOUR : CLEAR_COLOUR;
            const int cx = w.centre.x.raw() >> 12, cy = w.centre.y.raw() >> 12;
            if (o->shape == CollisionShape::WorldBoundary)
            {
                // The line across the screens, and a short tick along its normal.
                const fx12 nx = w.up.x, ny = w.up.y;
                for (int k = -600; k <= 600; k++)
                    plot(cx + (fx12(k) * -ny).roundToInt(), cy + (fx12(k) * nx).roundToInt());
                for (int k = 1; k <= 8; k++)
                    plot(cx + (fx12(k) * nx).roundToInt(), cy + (fx12(k) * ny).roundToInt());
                continue;
            }
            Vector2 points[MAX_POLYGON_POINTS];
            fx12 radius;
            const int n = CollisionObject2D::outline(w, o->shape, points, radius);
            if (o->shape == CollisionShape::Rect && !w.pointCount)
                for (Vector2 &p : points) // edges on the last pixel inside, as before
                    p = {p.x > w.centre.x ? p.x - 1 : p.x, p.y > w.centre.y ? p.y - 1 : p.y};
            outline(points, n, radius);
        }

        // Tile collision shapes in view.
        colour = TILE_COLOUR;
        for (int i = 0; i < world.tileLayerCount(); i++)
            world.forEachTileShape(*world.tileLayer(i), origin, Vector2{SCREEN_W, SCREEN_H},
                                   [&](const Vector2 *points, int count, fx12 radius) { outline(points, count, radius); });
    }
}

void drawShapes(uint32_t *screens[2])
{
    for (int i = 0; i < ENGINE_COUNT; i++) // each tree its own world
        drawShapesOf(app::stage().tree(Engine(i)), screens);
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

void init()
{
    HostState &h = host();
    pc_host::startDsiLinkStandIn();
    DL_ASSERT(SDL_Init(SDL_INIT_VIDEO), "SDL_Init failed: %s", SDL_GetError());
    const std::string title = std::string(gameName) + " (duality PC host)";
    h.showShapes = hostOptions().showShapes;
    h.pauseAfterFrame = hostOptions().startPaused;
    DL_ASSERT(SDL_CreateWindowAndRenderer(title.c_str(), SCREEN_W * startScale(),
                                          VIEW_H * startScale(), SDL_WINDOW_RESIZABLE, &h.window, &h.renderer),
              "can't open a window: %s", SDL_GetError());

    // Draw in DS pixels; SDL scales by whole numbers and maps the mouse back.
    SDL_SetRenderLogicalPresentation(h.renderer, SCREEN_W, VIEW_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    for (SDL_Texture *&t : h.screens)
    {
        t = SDL_CreateTexture(h.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        DL_ASSERT(t, "SDL_CreateTexture failed: %s", SDL_GetError());
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST); // sharp pixels
    }
    if (hostOptions().openMonitor)
        h.monitor.toggle(h.window); // beside the game window, as F4 opens it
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
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, 100))
        {
            drawWindow(); // after a resize or an uncovered window
            continue;
        }
        if (event.type == SDL_EVENT_QUIT)
            quit();
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode == SDL_SCANCODE_F4)
        {
            h.monitor.toggle(h.window);
            continue;
        }
        if (h.monitor.handleEvent(event))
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
            if (key == SDL_SCANCODE_F2)
                h.showShapes = !h.showShapes; // drawn from the next frame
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
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_EVENT_QUIT)
            quit();
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && event.key.scancode == SDL_SCANCODE_F4)
        {
            h.monitor.toggle(h.window); // from either window
            continue;
        }
        if (h.monitor.handleEvent(event))
            continue; // the monitor's window: not the game's input
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            quit(); // the game's window (the monitor's alone would leave SDL_EVENT_QUIT unsent)
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            if (event.key.scancode == SDL_SCANCODE_ESCAPE)
                quit();
            if (event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_4)
                setScale(1 + int(event.key.scancode - SDL_SCANCODE_1));
            if (event.key.scancode == SDL_SCANCODE_F5)
                scene_files::reloadCurrent(); // restart the running scene (re-reading its file)
            if (event.key.scancode == SDL_SCANCODE_F2)
                h.showShapes = !h.showShapes;
            if (event.key.scancode == SDL_SCANCODE_F3)
                h.lidClosed = !h.lidClosed;
            if (event.key.scancode == SDL_SCANCODE_F6 || event.key.scancode == SDL_SCANCODE_F7)
                h.paused = true; // F7 while running pauses too; while paused it steps
        }
    }
    if (h.paused)
        waitWhilePaused(); // returns on F6 (resumed) or F7 (one frame, then paused again)
    scene_files::poll(); // saved scene files reload (at the end of this frame)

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
    raw.touching = !h.lidClosed && SDL_GetMouseFocus() == h.window && (mouse & SDL_BUTTON_LMASK) && x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H;
    if (raw.touching)
    {
        raw.touchX = int(x);
        raw.touchY = int(y);
    }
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

int frameTimePercent()
{
    // PC time, not DS time: says nothing about performance on the DS.
    return int((SDL_GetTicksNS() - host().frameStart) * 100 / FRAME_NS);
}

void sleepUntilLidOpens()
{
    // Like the DS asleep: both screens dark, no sound, nothing runs, until F3.
    HostState &h = host();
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

void present(const DisplayState &state)
{
    presents++;
    pc_host::stepDsiLinkStandIn();
    HostState &h = host();
    for (Engine s : {Engine::Main, Engine::Sub})
    {
        const BgTileUpload &u = state[s].labelTiles; // label strips drawn this frame
        if (u.count > 0)
            h.engine.uploadBgTiles(s, BgLayer::Labels, u.first, u.source, u.count);
    }
    const uint64_t displayStart = SDL_GetTicksNS();
    h.engine.updateEcho(state[Engine::Main].effects.echo);
    h.engine.runGeometry(state.threeD);
    h.engine.render(state, h.pixels[0].data(), h.pixels[1].data());
    h.mainOnBottom = state.mainOnBottom;
    const uint32_t displayMicros = uint32_t((SDL_GetTicksNS() - displayStart) / 1000);
    uint32_t *screens[2] = {h.pixels[0].data(), h.pixels[1].data()};
    if (h.showShapes)
        drawShapes(screens);
    drawSelection(screens, state, h.monitor.oamOwners(), h.monitor.selection());
    drawOverlay(h.pixels[0].data());
    for (int i = 0; i < 2; i++)
        SDL_UpdateTexture(h.screens[i], nullptr, h.pixels[i].data(), SCREEN_W * int(sizeof(uint32_t)));

    drawWindow();
    if (h.pauseAfterFrame)
    {
        h.pauseAfterFrame = false;
        h.paused = true; // the next pollInput waits
    }
    h.monitor.frame(h.engine, state, displayMicros); // counters every frame; panels while open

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

} // namespace platform

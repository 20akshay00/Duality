// PC implementation of the platform interface: an SDL3 window imitating the DS.
// Design and walkthrough: docs/pc-host.html.
//
//   drawing   SoftSpriteEngine (soft_sprite_engine.h) turns each DisplayState into two
//             256x192 images exactly as the DS sprite hardware would; SDL shows them
//   input     keyboard -> buttons, left mouse button on the bottom screen -> stylus
//   timing    one frame per 1/59.83 s from a high-resolution clock (the DS's VBlank rate)
//   scenes    scene files are watched and reloaded (scene_files.h); F5 restarts the
//             running scene; problems are drawn over the top screen
//
// Only platform/pc includes SDL; the DS build, the tests and the converter skip
// this folder.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"
#include "duality/core/debug.h"
#include "duality/platform/pc/scene_files.h"
#include "duality/platform/pc/soft_sprite_engine.h"

#include <SDL3/SDL.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifndef DL_GAME_NAME
#define DL_GAME_NAME "duality"
#endif

using input::Button;

namespace {

constexpr int SCREEN_W = SoftSpriteEngine::WIDTH, SCREEN_H = SoftSpriteEngine::HEIGHT;
constexpr int GAP = 8;                         // logical pixels drawn between the screens
constexpr int VIEW_H = 2 * SCREEN_H + GAP;     // the window's logical height
constexpr uint64_t FRAME_NS = 16'715'280;      // 1 / 59.8261 Hz, the DS refresh rate
constexpr int DEFAULT_SCALE = 3;

struct Host
{
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *screens[2] = {};
    SoftSpriteEngine engine;
    std::vector<uint32_t> pixels[2] = {std::vector<uint32_t>(SCREEN_W * SCREEN_H),
                                       std::vector<uint32_t>(SCREEN_W * SCREEN_H)};
    uint64_t nextFrame = 0;  // when the next frame is due (ns)
    uint64_t frameStart = 0; // when this frame's work began (ns)
};

Host &host()
{
    static Host h; // constructed on first use, after main() has started
    return h;
}

const ScreenLayout LAYOUT{};

[[noreturn]] void quit()
{
    SDL_Quit();
    std::exit(0);
}

void setScale(int scale) { SDL_SetWindowSize(host().window, SCREEN_W * scale, VIEW_H * scale); }

// PC-only messages over the top screen: scene-file errors (until fixed) and a
// short "reloaded ..." notice.
void drawOverlay(uint32_t *top)
{
    constexpr uint32_t WHITE = 0xFFFFFFFFu, RED = 0xFF8C1C1Cu, GREEN = 0xFF1C6E2Eu;
    constexpr int COLS = SoftSpriteEngine::TEXT_COLS, ROWS = SoftSpriteEngine::TEXT_ROWS;

    std::vector<std::string> errors = scene_files::errors();
    if (!errors.empty())
    {
        int row = 0;
        SoftSpriteEngine::drawText(top, row++, 0, "SCENE FILE ERRORS - fix & save   ", WHITE, RED);
        for (const std::string &e : errors)
            for (size_t i = 0; i < e.size() && row < ROWS; i += COLS) // wrap long messages
            {
                std::string line = e.substr(i, COLS);
                line.resize(COLS, ' ');
                SoftSpriteEngine::drawText(top, row++, 0, line.c_str(), WHITE, RED);
            }
        return;
    }
    std::string notice = scene_files::notice();
    if (!notice.empty())
        SoftSpriteEngine::drawText(top, 0, 0, (" " + notice + " ").c_str(), WHITE, GREEN);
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

void init()
{
    Host &h = host();
    DL_ASSERT(SDL_Init(SDL_INIT_VIDEO), "SDL_Init failed: %s", SDL_GetError());
    DL_ASSERT(SDL_CreateWindowAndRenderer(DL_GAME_NAME " (duality PC host)", SCREEN_W * DEFAULT_SCALE,
                                          VIEW_H * DEFAULT_SCALE, SDL_WINDOW_RESIZABLE, &h.window, &h.renderer),
              "can't open a window: %s", SDL_GetError());

    // Draw in DS pixels; SDL scales by whole numbers and maps the mouse back.
    SDL_SetRenderLogicalPresentation(h.renderer, SCREEN_W, VIEW_H, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    for (SDL_Texture *&t : h.screens)
    {
        t = SDL_CreateTexture(h.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
        DL_ASSERT(t, "SDL_CreateTexture failed: %s", SDL_GetError());
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST); // sharp pixels
    }
    h.nextFrame = h.frameStart = SDL_GetTicksNS();
}

const ScreenLayout &screenLayout() { return LAYOUT; }

void pollInput(input::RawInput &raw)
{
    Host &h = host();
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_EVENT_QUIT)
            quit();
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat)
        {
            if (event.key.scancode == SDL_SCANCODE_ESCAPE)
                quit();
            if (event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_4)
                setScale(1 + int(event.key.scancode - SDL_SCANCODE_1));
            if (event.key.scancode == SDL_SCANCODE_F5)
                scene_files::reloadCurrent(); // restart the running scene (re-reading its file)
        }
    }
    scene_files::poll(); // saved scene files reload (at the end of this frame)

    const bool *keys = SDL_GetKeyboardState(nullptr);
    raw.buttons = 0;
    for (const KeyMap &k : KEYS)
        if (keys[k.key])
            raw.buttons |= uint32_t(k.button);

    // The stylus: left button held over the bottom screen.
    float wx, wy, x, y;
    SDL_MouseButtonFlags mouse = SDL_GetMouseState(&wx, &wy);
    SDL_RenderCoordinatesFromWindow(h.renderer, wx, wy, &x, &y); // window -> DS pixels
    y -= SCREEN_H + GAP;
    raw.touching = (mouse & SDL_BUTTON_LMASK) && x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H;
    if (raw.touching)
    {
        raw.touchX = int(x);
        raw.touchY = int(y);
    }
}

TileHandle uploadTiles(Screen screen, const uint8_t *pixels, int width, int height)
{
    return host().engine.upload(screen, pixels, width, height);
}

void freeTiles(Screen screen, TileHandle tiles) { host().engine.free(screen, tiles); }

void setSpritePalette(Screen screen, int first, const uint16_t *colors, int count)
{
    host().engine.setPalette(screen, first, colors, count);
}

void setBackdrop(Screen screen, uint16_t color) { host().engine.setBackdrop(screen, color); }

uint32_t ticks() { return uint32_t(SDL_GetTicksNS()); } // nanoseconds, low 32 bits

uint32_t ticksToMicros(uint32_t t) { return t / 1000u; }

int frameTimePercent()
{
    // PC time, not DS time: says nothing about performance on the DS.
    return int((SDL_GetTicksNS() - host().frameStart) * 100 / FRAME_NS);
}

void present(const DisplayState &state)
{
    Host &h = host();
    h.engine.render(state, h.pixels[0].data(), h.pixels[1].data());
    drawOverlay(h.pixels[0].data());
    for (int i = 0; i < 2; i++)
        SDL_UpdateTexture(h.screens[i], nullptr, h.pixels[i].data(), SCREEN_W * int(sizeof(uint32_t)));

    SDL_SetRenderDrawColor(h.renderer, 24, 24, 28, 255); // the gap and any letterboxing
    SDL_RenderClear(h.renderer);
    const SDL_FRect top{0, 0, SCREEN_W, SCREEN_H}, bottom{0, SCREEN_H + GAP, SCREEN_W, SCREEN_H};
    SDL_RenderTexture(h.renderer, h.screens[0], nullptr, &top);
    SDL_RenderTexture(h.renderer, h.screens[1], nullptr, &bottom);
    SDL_RenderPresent(h.renderer);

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

namespace debug {

void printAt(int row, int col, const char *fmt, ...)
{
    char text[256];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof text, fmt, args);
    va_end(args);
    host().engine.print(row, col, text);
}

} // namespace debug

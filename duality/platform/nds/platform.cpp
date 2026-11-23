// DS implementation of the platform interface.

#include "duality/platform/platform.h"

#include <nds.h>

using input::Button;

// input::Button deliberately mirrors the DS keypad bits; check that it does.
static_assert(uint32_t(Button::A) == KEY_A && uint32_t(Button::B) == KEY_B);
static_assert(uint32_t(Button::Select) == KEY_SELECT && uint32_t(Button::Start) == KEY_START);
static_assert(uint32_t(Button::Right) == KEY_RIGHT && uint32_t(Button::Left) == KEY_LEFT);
static_assert(uint32_t(Button::Up) == KEY_UP && uint32_t(Button::Down) == KEY_DOWN);
static_assert(uint32_t(Button::R) == KEY_R && uint32_t(Button::L) == KEY_L);
static_assert(uint32_t(Button::X) == KEY_X && uint32_t(Button::Y) == KEY_Y);

namespace platform {

namespace {
// The display draws 263 scanlines per frame: 192 visible, then 71 of VBlank.
// REG_VCOUNT is the line currently being drawn, so it doubles as a clock.
constexpr int LINES_PER_FRAME = 263;
constexpr int VBLANK_START = 192;
constexpr uint32_t BUTTON_BITS = 0x0FFF; // KEY_A ... KEY_Y
} // namespace

void pollInput(input::RawInput &raw)
{
    scanKeys();
    uint32_t keys = keysHeld();

    raw.buttons = keys & BUTTON_BITS;
    raw.touching = keys & KEY_TOUCH;
    if (raw.touching)
    {
        touchPosition t;
        touchRead(&t);
        raw.touchX = t.px;
        raw.touchY = t.py;
    }
}

int frameTimePercent()
{
    // Each frame's work starts just after VBlank begins (line 192).
    int lines = (REG_VCOUNT - VBLANK_START + LINES_PER_FRAME) % LINES_PER_FRAME;
    return lines * 100 / LINES_PER_FRAME;
}

void waitForVBlank()
{
    swiWaitForVBlank();
    oamUpdate(&oamMain);
    oamUpdate(&oamSub);
}

} // namespace platform

#include "engine/app.h"

#include <nds.h>

#include "engine/input.h"

namespace app {

namespace {
uint32_t frames_ = 0;
int cpuPercent_ = 0;

// The display draws 263 scanlines per frame: 192 visible, then 71 of VBlank.
// REG_VCOUNT is the line currently being drawn, so it doubles as a clock.
constexpr int LINES_PER_FRAME = 263;
constexpr int VBLANK_START = 192;
} // namespace

uint32_t frameCount() { return frames_; }
int cpuPercent() { return cpuPercent_; }

void run(Game &game)
{
    game.init();

    while (true)
    {
        input::poll();
        game.update();

        // Each frame's work starts just after VBlank begins (line 192).
        // Lines elapsed since then = how much of the frame we used.
        int lines = (REG_VCOUNT - VBLANK_START + LINES_PER_FRAME) % LINES_PER_FRAME;
        cpuPercent_ = lines * 100 / LINES_PER_FRAME;

        // Present. For now that just means copying the RAM OAM tables into
        // hardware during VBlank; this moves into the renderer once it exists.
        swiWaitForVBlank();
        oamUpdate(&oamMain);
        oamUpdate(&oamSub);
        frames_++;
    }
}

} // namespace app

// The frame loop. The engine owns it; a game supplies init() and update().
//
// Timing model: one update per display frame, locked to the 60 Hz VBlank.
// There is no dt. "Speed" means pixels per frame, exactly as on real DS games.
// If an update overruns the frame, that frame is shown twice (the game slows
// down rather than skipping ahead), which keeps behaviour deterministic.

#pragma once

#include <cstdint>

class Game
{
public:
    virtual ~Game() = default;
    virtual void init() {}     // once, before the first frame
    virtual void update() = 0; // once per frame
};

namespace app {

[[noreturn]] void run(Game &game); // never returns

uint32_t frameCount(); // frames since run() started

// Fraction of the last frame spent before presenting, in percent.
// Measured from the scanline counter; only meaningful below 100.
int cpuPercent();

} // namespace app

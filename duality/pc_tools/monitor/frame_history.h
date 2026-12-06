// FrameHistory: the stage times (app.h, FrameTimes) of the last FRAMES frames, plus
// the PC host's own work per frame, for the resource monitor's Time panel. PC only.
//
// These are PC microseconds. They show which stage grows as a scene does, not
// whether the DS keeps 60 frames per second: the DS is far slower and its costs
// are distributed differently (melonDS and the DS's own overlay answer that).

#pragma once

#include "duality/app.h"
#include "duality/platform/platform.h"

#include <algorithm>
#include <cstdint>

// The PC host's own work, outside the engine's stages.
enum class HostStage : uint8_t
{
    Display, // the display emulator drawing both screens
    Monitor, // the resource monitor: collecting and drawing
};
constexpr int HOST_STAGE_COUNT = 2;
constexpr const char *HOST_STAGE_NAMES[HOST_STAGE_COUNT] = {"PC: display emulator", "PC: monitor"};

// All stages a row of the Time panel can show: the engine's, then the host's.
constexpr int TIMED_STAGE_COUNT = FRAME_STAGE_COUNT + HOST_STAGE_COUNT;

class FrameHistory
{
public:
    static constexpr int FRAMES = 240; // 4 seconds

    // One frame's times, written over the oldest.
    void push(const FrameTimes &engine, const uint32_t (&host)[HOST_STAGE_COUNT])
    {
        float *row = micros_[next_];
        for (int i = 0; i < FRAME_STAGE_COUNT; i++)
            row[i] = float(platform::ticksToMicros(engine.ticks[i]));
        for (int i = 0; i < HOST_STAGE_COUNT; i++)
            row[FRAME_STAGE_COUNT + i] = float(host[i]);
        next_ = (next_ + 1) % FRAMES;
        filled_ = std::min(filled_ + 1, FRAMES);
    }

    int filled() const { return filled_; }

    // Stage `stage`'s values, oldest first, into `out` (FRAMES floats; the
    // missing start is 0 until FRAMES frames have passed).
    void series(int stage, float *out) const
    {
        for (int i = 0; i < FRAMES; i++)
            out[i] = micros_[(next_ + i) % FRAMES][stage];
    }

    float latest(int stage) const { return micros_[(next_ + FRAMES - 1) % FRAMES][stage]; }
    float average(int stage) const { return sum(stage) / float(std::max(filled_, 1)); }
    float highest(int stage) const
    {
        float m = 0;
        for (int i = 0; i < FRAMES; i++)
            m = std::max(m, micros_[i][stage]);
        return m;
    }

private:
    float sum(int stage) const
    {
        float s = 0;
        for (int i = 0; i < FRAMES; i++)
            s += micros_[i][stage];
        return s;
    }

    float micros_[FRAMES][TIMED_STAGE_COUNT] = {};
    int next_ = 0, filled_ = 0;
};

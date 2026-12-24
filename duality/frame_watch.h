// FrameWatch: dropped frames and where frame time goes, measured on the console itself
// (docs/learning/phase-log.md, phase 16; site/internals/frame.md). The engine feeds it every frame (app.cpp); it never
// changes how the game runs.
//
// A frame is dropped when the work between two presents took longer than one display frame
// (1/60 s): the platform counts VBlanks, and two or more between presents means the screen
// showed the last picture again. The PC host's own timings say nothing about this (the PC is
// many times faster than a DS), so the DS reports it itself:
//
//   - every second with drops, a line in the log (melonDS's terminal, the editor's Output):
//       frames dropped: 3 in the last second; slowest frame 32.4 ms: render 11.3 (lines 9.9), audio 0.2
//   - app::showFrameTimes(true): the second's averages on the debug text layer.
//
// Stage times are kept in ticks and converted once a second (a conversion is a 64-bit division
// on the DS).

#pragma once

#include "duality/app.h"

#include <cstdint>

class FrameWatch
{
public:
    static constexpr int SECOND = 60; // VBlanks one report covers

    // One second's figures, in microseconds.
    struct Second
    {
        uint32_t stageMicros[FRAME_STAGE_COUNT] = {}; // per frame, on average
        uint32_t imageMicros = 0, spriteMicros = 0, textMicros = 0, lineMicros = 0; // render's parts, on average
        uint32_t slowestStages[FRAME_STAGE_COUNT] = {}; // the slowest frame's stages
        uint32_t slowestLineMicros = 0;                 // and its line tables
        uint32_t slowestMicros = 0;                     // its stages added up
        int frames = 0;                                 // frames presented
        int dropped = 0;                                // VBlanks that showed an old picture
        int idle = 0;                                   // idle frames (nodes/tree/idle_frames.h)
        // The CPU's time in the loop per 60 VBlanks, run and idle frames together: the stages, not
        // present()'s copies. With idle frames on, the second runs until the next frame that runs.
        uint32_t busyMicros = 0;
        uint32_t geometrySendMicros = 0;                // the 3D list's send, on average (DS)
        uint32_t slowestGeometrySendMicros = 0;         // and its longest
    };

    // After each frame: the platform's VBlank count after present, the frame's stages (ticks),
    // the renderer's figures and the last 3D send (platform::geometrySendTicks). True when a
    // second has ended: lastSecond() is new.
    bool frame(uint32_t vblanks, const FrameTimes &times, const RenderStats &render, uint32_t geometrySendTicks = 0);
    // After an idle frame's VBlank (nodes/tree/idle_frames.h): the picture stayed on purpose, not dropped.
    // `ticks`: the idle frame's own work (input, audio), for busyMicros.
    void idleFrame(uint32_t vblanks, uint32_t ticks)
    {
        lastVBlanks_ = vblanks;
        idleTicks_ += ticks;
        idleNow_++;
    }

    // The slowest single frame since the first, whichever second it fell in (a scene change's hitch), in
    // microseconds: its stages, their sum, and which frame it was (the first is 1, and is never the worst:
    // it only starts the count).
    struct Frame
    {
        uint32_t stageMicros[FRAME_STAGE_COUNT] = {};
        uint32_t micros = 0;
        uint32_t number = 0;
    };

    uint32_t dropped() const { return dropped_; } // since the first frame
    const Second &lastSecond() const { return last_; }
    // Of the seconds so far, the one with the most drops (then the slowest frame); empty before the first.
    const Second &worstSecond() const { return worst_; }
    // Converted on each call (ten 64-bit divisions): for a report, not every frame.
    Frame worstFrame() const;

    // A second as one log line, drops or not (a replay's report, input_replay.h):
    //   dropped 0, frame mean 6.1 ms, 3d send max 1.8 ms, slowest 6.4 ms: render 3.2, propagate 1.2, process 1.1
    static int summarize(const Second &s, char *out, int size);
    // A frame as one log line: worst frame 41.2 ms (frame 312): scene change 38.0, render 2.1, process 0.4
    static int summarize(const Frame &f, char *out, int size);

    // The last second as one log line, if it dropped frames (else 0 and nothing written).
    int describe(char *out, int size) const;

private:
    bool started_ = false;
    uint32_t lastVBlanks_ = 0, secondStart_ = 0;
    uint32_t dropped_ = 0;
    // The second so far: raw sums (ticks for stages, microseconds for render's parts).
    uint64_t stageTicks_[FRAME_STAGE_COUNT] = {};
    uint32_t imageMicros_ = 0, spriteMicros_ = 0, textMicros_ = 0, lineMicros_ = 0;
    uint32_t slowestTicks_ = 0;
    FrameTimes slowest_;
    uint32_t slowestLineMicros_ = 0;
    uint64_t geometrySendTicks_ = 0;
    uint32_t slowestGeometrySendTicks_ = 0;
    int frames_ = 0, droppedNow_ = 0, idleNow_ = 0;
    uint64_t idleTicks_ = 0;
    int seconds_ = 0;
    Second last_, worst_;
    uint32_t framesSoFar_ = 0, worstFrameTicks_ = 0, worstFrameNumber_ = 0;
    FrameTimes worstFrame_;
};

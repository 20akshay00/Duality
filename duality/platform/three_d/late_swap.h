// LateSwap: when to leave out one frame's 3D list so that the lists after it are on time again.
//
// A list ends with SWAP_BUFFERS, which halts the geometry engine until the next VBlank. A list that ends just
// after a VBlank (one slow frame is enough, a scene's first for example) therefore holds the engine for the
// whole next frame. The next list waits behind it, ends just after its own VBlank, and so on without end:
// every 3D picture is a frame behind the 2D layers and the input, and the box tests that cull meshes can't
// run (platform::runGeometryTests), since they would wait behind the swap too.
//
// Leaving out one list breaks the chain: the last picture stays for a frame, and the next list finds the
// engine free. Only where a list would then be done before VBlank, though. A scene whose frame and list
// together take longer than a frame needs the overlap: without it, it would show 30 pictures a second.

#pragma once

#include <cstdint>

class LateSwap
{
public:
    // Frames in a row that must have had the time, so that a scene near the limit doesn't skip now and then.
    static constexpr int FRAMES_WITH_TIME = 4;

    // Asked once a frame, before sending its list. `waiting`: the last list's swap hasn't happened yet.
    // `engineTicks`: how long the engine worked on that list, its wait left out. `ticksLeft`: until VBlank.
    // `margin`: how much of it must be left over. True: don't send this one.
    bool leaveOut(bool waiting, uint32_t engineTicks, uint32_t ticksLeft, uint32_t margin)
    {
        framesWithTime_ = waiting && uint64_t(engineTicks) + margin < ticksLeft ? framesWithTime_ + 1 : 0;
        if (framesWithTime_ < FRAMES_WITH_TIME)
            return false;
        framesWithTime_ = 0;
        return true;
    }

private:
    int framesWithTime_ = 0;
};

// InputRecorder: writes the owner's play as an input script (the PC host's --record FILE), so a
// bug found by hand can be replayed with --input. Frames whose input is the same are joined
// into one range; frames that hold nothing are left out. SDL-free, so the tests build it.

#pragma once

#include "duality/core/input/input.h"

#include <string>

class InputRecorder
{
public:
    // `micThreshold`: the level (fx12 raw) from which the microphone counts as "Mic".
    explicit InputRecorder(int micThreshold) : micThreshold_(micThreshold) {}

    void add(const input::RawInput &raw); // the next frame's input, from frame 0
    std::string text() const;             // the script so far

private:
    struct FrameInput
    {
        uint32_t buttons = 0; // Mic included
        bool touching = false;
        int touchX = 0, touchY = 0;
        bool lidClosed = false;
        bool operator==(const FrameInput &) const = default;
    };
    void writeRun(std::string &out) const;

    int micThreshold_;
    std::string done_;      // the finished lines
    FrameInput run_;        // the input of the run being counted
    int runFirst_ = 0, frames_ = 0;
};

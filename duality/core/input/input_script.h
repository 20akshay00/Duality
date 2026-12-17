// InputScript: what a replay holds down on each frame: the PC host's --input FILE, and the DS's
// `build REPLAY=FILE` (duality/input_replay.h), which compiles the script into a ROM of its own.
//
// One instruction per line, frames counted from the game's first frame (0), ranges inclusive:
//
//   # walk up the steps, then cast
//   0-59     Right
//   60       A
//   90-150   A Up
//   200      touch 128 96
//   240-250  touch 40 96 -> 200 96
//   300-310  lid
//
// After the frames come any number of items: a button (A B X Y L R Start Select Up Down Left
// Right, any case), Mic (a loud blow), "touch X Y" (the stylus on the bottom screen, in its
// pixels), "touch X Y -> X Y" (the stylus moving in a straight line from the first point, on the
// line's first frame, to the second, on its last: a drag or a flick) or "lid" (closed). Lines that cover the same frame combine; a frame no line covers
// holds nothing. The PC host's recorder (platform/pc/input_script/input_recorder.h) writes the same
// format.

#pragma once

#include "duality/core/input/input.h"

#include <string>
#include <string_view>
#include <vector>

class InputScript
{
public:
    // Reads a script. Each problem is added to `errors` as "line N: what"; false if there was any.
    static bool parse(std::string_view text, InputScript &script, std::vector<std::string> &errors);

    // The input of `frame`, replacing what `raw` held (the microphone level too).
    void apply(int frame, input::RawInput &raw) const;

    bool lidClosedAt(int frame) const;
    int lastFrame() const; // the last frame any line covers; -1 for an empty script

private:
    struct Line
    {
        int first = 0, last = 0; // inclusive
        uint32_t buttons = 0;    // input::Button bits, Mic included
        bool touching = false;
        int touchX = 0, touchY = 0;
        int toX = 0, toY = 0; // where a moving touch ends (on `last`); the start for a still one
        bool lidClosed = false;
    };
    std::vector<Line> lines_;
};

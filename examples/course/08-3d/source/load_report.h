// The bottom screen's report (course chapter 8): what the 3D hardware says about the top screen's
// load (platform::threeDLoad), read once a frame. On a DS, DSi or 3DS:
//   - "lines ahead" is the fewest lines the 3D engine's 48-line cache held ahead of the screen
//     during the last frame (RDLINES_COUNT). Near 0 the busiest lines are about to come out late.
//   - "late frames" counts frames in which a line wasn't ready when the screen needed it.
// On the PC host the timing isn't modelled: "lines ahead" shows --, and the busiest line's
// polygon count stands in for it.
//
// Written with debug text, which is for development; a game's text is Labels.

#pragma once

#include "quad_stack.h"

#include "duality/core/debug.h"
#include "duality/nodes/object/node.h"
#include "duality/platform/platform.h"

/// Prints what the 3D hardware reports about the top screen's load.
class LoadReport : public Node
{
    DL_NODE(LoadReport, Node)

public:
    void process() override
    {
        const platform::ThreeDLoad load = platform::threeDLoad();
        // A late frame stays counted for a second, so one flicker can still be read.
        recentLate_[frame_ % 60] = load.lineUnderflow;
        frame_++;
        int late = 0;
        for (bool l : recentLate_)
            late += l;
        if (load.lineUnderflow)
            lateTotal_++;
        if (load.ramOverflow)
            overflowTotal_++;

        debug::printAt(0, 0, "Top screen's 3D load");
        debug::printAt(2, 1, "quads in the stack  %4d    ", stackDrawn);
        debug::printAt(3, 1, "  %3d px wide, %3d lines   ", stackWidth, stackHeight);
        debug::printAt(4, 1, "polygons kept %4d of 2048 ", load.polygons);
        debug::printAt(5, 1, "vertices kept %4d of 6144 ", load.vertices);
        if (load.bufferedLines >= 0)
            debug::printAt(7, 1, "lines ahead   %2d of 46      ", load.bufferedLines);
        else
            debug::printAt(7, 1, "lines ahead   -- (PC)       ");
        debug::printAt(8, 1, "late frames   %2d a second   ", late);
        debug::printAt(9, 1, "   since start %5d        ", lateTotal_);
        debug::printAt(10, 1, "frames over 2048 %5d     ", overflowTotal_);
        if (load.busiestLine > 0)
            debug::printAt(11, 1, "busiest line %4d polygons ", load.busiestLine);

        // 32 columns a row.
        debug::printAt(14, 0, "Up/Down  4 quads more / fewer");
        debug::printAt(15, 0, "R/L      256 more / fewer");
        debug::printAt(16, 0, "Right/Left  wider / narrower");
        debug::printAt(17, 0, "A        taller (16-192 lines)");
        debug::printAt(19, 0, "Pile quads up until the band");
        debug::printAt(20, 0, "goes wrong, then write down the");
        debug::printAt(21, 0, "count (README.md has a table).");
    }

private:
    bool recentLate_[60] = {};
    int frame_ = 0, lateTotal_ = 0, overflowTotal_ = 0;
};

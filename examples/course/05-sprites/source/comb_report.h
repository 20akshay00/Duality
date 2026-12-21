// The bottom screen's report (course chapter 5): how many sprites the comb on the top screen has,
// how many of the 128 sprite table entries and 32 rotation settings the main engine used last
// frame (the renderer's own counts), and what the Game Boy Advance's documented line budget would
// predict, to compare with the teeth you actually see on the DS.
//
// Written with debug text, which is for development; a game's text is Labels.

#pragma once

#include "comb.h"

#include "duality/app.h"
#include "duality/core/debug.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/servers/renderer.h"

/// Prints the comb's counts and the GBA's prediction for it.
class CombReport : public Node
{
    DL_NODE(CombReport, Node)

public:
    // GBATEK, "LCD OBJ - Overview": the Game Boy Advance's sprite time per line, and what a sprite
    // costs by its width n: n cycles, or 10 + 2n when rotated or scaled (n doubled by double size,
    // which duality always turns on for those). The DS's figures aren't documented.
    static constexpr int GBA_LINE_CYCLES = 1210;

    void process() override
    {
        const CombState &s = combState;
        const RenderStats &stats = app::renderStats();
        const int main = int(Engine::Main);

        debug::printAt(0, 0, "Sprites on the line  %3d       ", s.count);
        debug::printAt(1, 0, "Width %2d pixels, %s", s.width, s.mirrored ? "mirrored    " : "not mirrored");

        debug::printAt(3, 0, "Main engine, last frame");
        debug::printAt(4, 1, "sprite table   %3d of 128", stats.sprites[main]);
        debug::printAt(5, 1, "left out       %3d       ", stats.dropped[main]);
        debug::printAt(6, 1, "rotation sets  %3d of 32 ", stats.matrices[main]);

        const int cost = s.mirrored ? 10 + 2 * (2 * s.width) : s.width;
        const int fits = GBA_LINE_CYCLES / cost;
        const int listed = s.count < 128 ? s.count : 128;
        debug::printAt(8, 0, "A GBA would spend %3d cycles", cost);
        debug::printAt(9, 0, "per sprite of %d it has.", GBA_LINE_CYCLES);
        debug::printAt(10, 0, "It would draw %3d of these %3d.", fits < listed ? fits : listed, listed);

        // 32 columns a row.
        debug::printAt(12, 0, "Each sprite shows one bar, 2");
        debug::printAt(13, 0, "pixels apart. Bars reaching up");
        debug::printAt(14, 0, "to the 48 mark are 48 sprites.");
        debug::printAt(15, 0, "Where the bars stop is how many");
        debug::printAt(16, 0, "the DS drew on those lines.");

        debug::printAt(18, 0, "Up / Down    16 more / fewer");
        debug::printAt(19, 0, "Right / Left one more / fewer");
        debug::printAt(20, 0, "A            width 8 16 32 64");
        debug::printAt(21, 0, "B            mirrored on / off");
    }
};

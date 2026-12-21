// The bottom screen's report (course chapter 6): the top screen's palettes for 16-colour sprites
// (16 per screen) and how they're used, from duality's own counts: slots in use, tinted copies
// among them, and tinted sprites drawn untinted last frame because no slot was free.
//
// Written with debug text, which is for development; a game's text is Labels.

#pragma once

#include "creatures.h"

#include "duality/app.h"
#include "duality/core/debug.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/render/textures/sprite_palettes.h"

/// Prints the top screen's palette counts.
class PaletteReport : public Node
{
    DL_NODE(PaletteReport, Node)

public:
    void process() override
    {
        const RenderStats &stats = app::renderStats();
        const int main = int(Engine::Main);

        debug::printAt(0, 0, "Top screen, 16-colour palettes");
        debug::printAt(2, 1, "in use          %2d of 16", sprite_palettes::used(Engine::Main, SpriteFormat::Bpp4));
        debug::printAt(3, 1, "tinted copies   %2d      ", stats.tintedPalettes[main]);
        debug::printAt(4, 1, "drawn untinted  %2d      ", stats.tintsLeftOut[main]);
        debug::printAt(5, 1, "extra creatures %2d of %d", extraCreatures, Creatures::MAX_EXTRA);

        // 32 columns a row.
        debug::printAt(7, 0, "Two images: the creature, and");
        debug::printAt(8, 0, "its copy whose belly cycles.");
        debug::printAt(9, 0, "Each team's tint is one copy of");
        debug::printAt(10, 0, "the palette, shared by both.");
        debug::printAt(11, 0, "Each new tint takes one more.");

        debug::printAt(14, 0, "A     flash Red1 (a tween)");
        debug::printAt(15, 0, "Up    a creature in a new tint");
        debug::printAt(16, 0, "Down  one fewer");
    }
};

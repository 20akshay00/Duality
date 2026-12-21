// The bottom screen's report (course chapter 7): what the top screen's compositing costs, from
// duality's own counts: see-through things drawn at another level than the screen's one, bitmap
// sprites, and ScreenWindows left out because the screen's two shaped windows are taken.
//
// Written with debug text, which is for development; a game's text is Labels.

#pragma once

#include "garden.h"

#include "duality/app.h"
#include "duality/core/debug.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/servers/renderer.h"

/// Prints the top screen's compositing counts.
class LayerReport : public Node
{
    DL_NODE(LayerReport, Node)

public:
    void process() override
    {
        const RenderStats &stats = app::renderStats();
        const int main = int(Engine::Main);

        debug::printAt(0, 0, "Top screen");
        debug::printAt(2, 1, "ghost          %s", ghostSeeThrough ? "see-through" : "solid      ");
        debug::printAt(3, 1, "at another level   %2d", stats.alphaMismatches[main]);
        debug::printAt(4, 1, "bitmap sprites     %2d", stats.bitmapSprites[main]);
        debug::printAt(5, 1, "lanterns on ground %2d", lanternsShown);
        debug::printAt(6, 1, "windows left out   %2d", stats.windowsLeftOut[main]);

        // 32 columns a row.
        debug::printAt(8, 0, "The walker is between the two");
        debug::printAt(9, 0, "image layers: under the crown,");
        debug::printAt(10, 0, "over the trunk, even behind it.");
        debug::printAt(11, 0, "A see-through ghost blends with");
        debug::printAt(12, 0, "the grass, not with the coins.");

        debug::printAt(15, 0, "D-pad walk");
        debug::printAt(16, 0, "A     night / day (a tween)");
        debug::printAt(17, 0, "B     ghost see-through / solid");
        debug::printAt(18, 0, "Y     one more lantern");
    }
};

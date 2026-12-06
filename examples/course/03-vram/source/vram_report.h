// The bottom screen's report (course chapter 3): what the VRAM recipe in force gives each engine
// and the 3D engine, read from the engine (screen_plan::vram(), the same answer the screens are
// laid out with), redrawn whenever the recipe changes.
//
// It is written with debug text, not Labels, on purpose: Labels need 48 KB of background memory,
// and the "3DAllVram" recipe leaves the bottom screen 32 KB. Debug text needs 16 KB.

#pragma once

#include "duality/core/debug.h"
#include "duality/nodes/object/node.h"
#include "duality/render/textures/screen_plan_change.h"

#include <cstdint>

/// Prints what each part of the console got from the VRAM recipe.
class VramReport : public Node
{
    DL_NODE(VramReport, Node)

public:
    void process() override
    {
        const uint32_t generation = screen_plan::recipeGeneration();
        if (shown_ && generation == generation_)
            return;
        shown_ = true;
        generation_ = generation;
        show();
    }

private:
    static int kb(int bytes) { return bytes / 1024; }
    static const char *yesNo(bool yes) { return yes ? "yes" : "no "; }

    void show()
    {
        const VramAssignment &a = screen_plan::vram();
        const char *name = builtInRecipeName(screen_plan::recipe());
        debug::printAt(0, 0, "VRAM recipe %-20s", name ? name : "(the game's own)");

        const char *titles[ENGINE_COUNT] = {"Main engine (top)", "Sub engine (bottom)"};
        for (int e = 0; e < ENGINE_COUNT; e++)
        {
            const EngineVram &v = a.engines[e];
            const int row = 2 + e * 6;
            debug::printAt(row, 0, "%s", titles[e]);
            debug::printAt(row + 1, 1, "backgrounds  %3d KB of 128", kb(v.bgBytes));
            debug::printAt(row + 2, 1, "sprites      %3d KB of 128", kb(v.spriteBytes));
            debug::printAt(row + 3, 1, "Image layers %s", yesNo(v.bgExtPaletteSlots & 0xC));
            debug::printAt(row + 4, 1, "8-bit sprites %s", yesNo(v.spriteExtPalettes));
        }

        int slots = 0;
        for (int s = 0; s < 4; s++)
            slots += a.textureSlots >> s & 1;
        const bool compressed = (a.textureSlots & 2) && (a.textureSlots & 5);
        debug::printAt(14, 0, "3D engine");
        debug::printAt(15, 1, "textures     %3d KB of 512", slots * 128);
        debug::printAt(16, 1, "palettes     %3d KB", kb(a.texturePaletteBytes));
        debug::printAt(17, 1, "4x4 textures %s", yesNo(compressed));

        // 32 columns a row.
        debug::printAt(19, 0, "Labels need 48 KB of background");
        debug::printAt(20, 0, "memory. With 3DAllVram this");
        debug::printAt(21, 0, "screen has 32 KB, so this text");
        debug::printAt(22, 0, "is debug text, which needs 16.");
        debug::printAt(23, 0, "Left / Right: another recipe");
    }

    bool shown_ = false;
    uint32_t generation_ = 0;
};

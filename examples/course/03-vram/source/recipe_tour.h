// The VRAM tour (course chapter 3, site/onboarding/vram.md): four top-screen scenes, one per
// built-in VRAM recipe, each using what its recipe leaves the main engine. Left and Right load
// the previous or next one; a scene's recipe comes with it, so every step maps the banks anew.
// The bottom screen's report (source/vram_report.h) shows what the recipe gave.

#pragma once

#include "duality/core/color.h"
#include "duality/core/input/input.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/servers/renderer.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/textures/texture.h"

#include <cstdint>

inline constexpr uint16_t TOUR_PALETTE[] = {rgb15(31, 20, 8)};

inline void drawTourBall(Canvas &c) // a disc 16 pixels across
{
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            const int dx = 2 * x - 15, dy = 2 * y - 15;
            if (dx * dx + dy * dy <= 256)
                c.set(x, y, 1);
        }
}

inline Texture tourBallTexture = Texture::procedural("ball", 16, 16, drawTourBall);

/// One stop of the tour: Left and Right load the scenes on either side.
class RecipeTour : public Node
{
    DL_NODE(RecipeTour, Node)

public:
    /// The scene Left loads.
    const char *previousScene = "vram_all_vram";
    /// The scene Right loads.
    const char *nextScene = "vram_3d";

    void ready() override
    {
        render::setPalette(1, TOUR_PALETTE, 1);
        render::setBackdrop(rgb15(4, 6, 12));
    }

    void process() override
    {
        if (input::pressed("next_recipe"))
            tree()->changeScene(nextScene);
        else if (input::pressed("previous_recipe"))
            tree()->changeScene(previousScene);
    }
};

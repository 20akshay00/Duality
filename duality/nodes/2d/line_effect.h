// LineEffect: a line program (docs/compositor.html, section 3). Once per frame, before the
// screen is drawn, the engine calls line() for each of the screen's 192 lines with that
// line's registers (display_state.h, LineState): each image layer's matrix and reference
// point, the text layer's scroll, the two windows' edges. An effect changes what it wants;
// an HBlank DMA then copies each line's registers into the hardware just before the line
// is drawn. Like a fragment shader, but per line: it can't change things within a line,
// read pixels, or move sprites.
//
//     class Ripple : public LineEffect        // a game's own, as a script
//     {
//         DL_NODE(Ripple, LineEffect)
//     public:
//         void line(Engine, int y, LineState &s) const override
//         {
//             s.images[0].refX += (sinFx(y * 1024 + phase) * 6).raw() >> 4; // fx12 -> 1/256 pixel
//         }
//         void process() override { phase = (phase + 400) & 0x7FFF; }
//         int phase = 0;
//     };
//
// The registers arrive as the renderer placed the layers (with a turned layer's reference
// point already advanced line by line) and the game's ScreenWindows drew the windows; effects
// run in tree order, each on what the one before left. A transition's mask then takes the
// windows. Hidden effects (visible off) don't run. Built in: WaveEffect, PerspectiveEffect.

#pragma once

#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/2d/sprite2d.h" // Screens
#include "duality/platform/display_state.h"

/// A line program: changes each line's display registers (layer placement, text scroll, window edges)
/// before the screen is drawn, for waves, perspective floors and other per-line effects.
///
/// Make your own by deriving from it and overriding line(); WaveEffect and PerspectiveEffect are built in.
class LineEffect : public Node2D
{
    DL_NODE(LineEffect, Node2D)

public:
    /// Which screens it applies to.
    Screens screens = Screens::Both;

    // Called once per line (0..191) of each screen it applies to, before the frame is drawn.
    virtual void line(Engine engine, int y, LineState &state) const
    {
        (void)engine;
        (void)y;
        (void)state;
    }

    // Engine: the image layers (bit 1 << layer) this effect places itself. The renderer then
    // loads such a layer's image whole into its map, from the top-left cell (at most 64 x 64
    // cells, 512 x 512 pixels), at the identity placement, instead of the part the screen sees;
    // repeated to fill the map, and the map wrapping, if tilesLayers().
    virtual uint8_t ownedLayers() const { return 0; }
    virtual bool tilesLayers() const { return false; }
};

// RawLineEffect: a line effect on the raw registers (docs/compositor.html, section 3): every
// register the line table holds (display_state.h, LineState: the text layer's scroll, both
// rotation layers' matrix and reference point, the windows' edges and rules, the mosaic
// sizes, the blend control, levels and fade), as the hardware takes them. For what the
// friendlier LayerEffect and ScreenEffect don't offer; the PC host reads the same registers,
// so it shows what the DS would.
//
//     class Venetian : public RawLineEffect
//     {
//         DL_NODE(Venetian, RawLineEffect)
//     public:
//         void line(Engine, int y, LineState &r) const override
//         {
//             if ((y / 8) & 1) r.windowOut = 0; // every other band: outside the windows, nothing
//         }
//     };
//
// They run after the layer and screen effects, in tree order; a transition's mask comes after
// them (it takes the windows while it runs).

#pragma once

#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/2d/sprite2d.h" // Screens
#include "duality/platform/display_state.h"

/// A line effect on the raw display registers: every register the line table holds, as the hardware takes
/// them. The last word for inventive uses the other line effects don't cover.
///
/// Make your own by deriving from it and overriding line().
class RawLineEffect : public Node2D
{
    DL_NODE(RawLineEffect, Node2D)

public:
    /// Which screens it applies to.
    Screens screens = Screens::Both;

    // Called once per line (0..191) of each screen it applies to, before the frame is drawn.
    virtual void line(Engine engine, int y, LineState &registers) const
    {
        (void)engine;
        (void)y;
        (void)registers;
    }
};

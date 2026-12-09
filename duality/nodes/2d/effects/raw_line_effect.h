// RawLineEffect: a line effect on the raw registers (docs/learning/compositor.html, section 3): every
// register the line table holds (display_state.h, LineState: the 3D picture's and the text layer's scroll, both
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

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h" // Screens
#include "duality/platform/display_state.h"

/// A line effect that sets the display registers directly, line by line, for what the other line
/// effects don't cover.
///
/// The DS draws each screen one line (one row of pixels; a screen has 192) at a time, and between two
/// lines the hardware copies new values into the display registers (the settings that say how layers are
/// placed, where the windows are, how colours blend). This effect hands a script those registers for each
/// line, as the hardware takes them. Reach for it only for what `LayerEffect` (one layer's place and
/// opacity) and `ScreenEffect` (the backdrop and fade) don't offer: window edges and rules, mosaic sizes,
/// the blending control and levels.
///
/// It can be placed anywhere in the tree; `screens` says which screens it applies to. A script's subclass
/// overrides `line()`, which receives the line's number and a `LineState` holding every register of that
/// line, and changes them:
///
///     class Venetian : public RawLineEffect
///     {
///         DL_NODE(Venetian, RawLineEffect)
///     public:
///         void line(Engine, int y, LineState &r) const override
///         {
///             if ((y / 8) & 1) r.windowOut = 0; // every other band: outside the windows, nothing
///         }
///     };
///
/// `line()` runs 192 times a frame for each screen it applies to, before the frame is drawn, so keep it to a
/// few operations. Raw effects run after the layer and screen effects, in tree order; a transition's mask
/// (iris, wipe, slide) comes after them and takes the windows while it runs. Each line copies 13 words of
/// registers when only placement and window edges vary, 18 when window rules, mosaic or blending vary too.
/// The PC host reads the same registers, so it shows what the DS would.
class RawLineEffect : public Node2D
{
    DL_NODE(RawLineEffect, Node2D)

public:
    /// Which screens it applies to.
    Screens screens = Screens::Both;

    /// Called once per line `y` (0..191) of each screen it applies to, before the frame is drawn:
    /// change `registers` to set that line's display registers as the hardware takes them.
    ///
    /// It runs 192 times a frame per screen, so keep it to a few operations; it runs after the layer
    /// and screen effects, in tree order.
    virtual void line(Engine engine, int y, LineState &registers) const
    {
        (void)engine;
        (void)y;
        (void)registers;
    }
};

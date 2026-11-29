// ScreenEffect: a line effect on a whole screen's settings (docs/compositor.html, section 3):
// the child of the ScreenEnvironment whose screens it changes. Once per frame, before the
// screen is drawn, the engine calls line() for each of the 192 lines with that line's
// backdrop colour and fade; an HBlank DMA copies them into the hardware just before the line
// is drawn. Sky gradients, a fade that thickens down the screen, scanline flicker.
//
//     class Scanlines : public ScreenEffect
//     {
//         DL_NODE(Scanlines, ScreenEffect)
//     public:
//         void line(Engine, int y, ScreenLine &l) const override { if (y & 1) l.fade = -3; }
//     };
//
// They run after the layer effects, in tree order. The backdrop's colour per line costs
// another DMA channel; only one screen at a time has one (the main engine's, if both ask;
// the resource monitor counts the other). Built in: GradientEffect. For every register:
// RawLineEffect.

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/2d/node2d.h"
#include "duality/platform/display_state.h"

/// One line of a screen, as a ScreenEffect sees it.
struct ScreenLine
{
    /// The colour where nothing is drawn, on this line.
    Color backdrop;
    /// The fade on this line: towards black (-16..-1) or white (1..16), 0 none.
    ///
    /// It applies where the ScreenEnvironment's fade does: images, sprites and the backdrop, and Labels
    /// with fadeLabels.
    int fade = 0;
};

/// A line effect on a whole screen: the backdrop colour and the fade, line by line (sky gradients, a fade
/// down the screen). The child of a ScreenEnvironment: its screens.
///
/// Make your own by deriving from it and overriding line(); GradientEffect is built in.
class ScreenEffect : public Node2D
{
    DL_NODE(ScreenEffect, Node2D)

public:
    /// Called once per line `y` (0..191) of each of its ScreenEnvironment's screens, before the frame is
    /// drawn: change `line` to set that line's backdrop colour and fade.
    ///
    /// It runs 192 times a frame per screen, so keep it to a few operations. `engine` is the one drawing
    /// that screen (Main or Sub).
    virtual void line(Engine engine, int y, ScreenLine &line) const
    {
        (void)engine;
        (void)y;
        (void)line;
    }

protected:
    void engineEnterTree() override; // checks the parent
};

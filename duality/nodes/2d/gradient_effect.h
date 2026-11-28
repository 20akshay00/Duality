// GradientEffect: the backdrop (where nothing is drawn) fading from one colour to another down
// the screen, a colour per line (docs/compositor.html, section 3): skies, sunsets, the deep sea.
// A ScreenEffect: the child of a ScreenEnvironment (its screens).
//
//     { "name": "Sky", "type": "GradientEffect", "parent": "Look",
//       "props": { "from": "#203070", "to": "#ff9040", "top": 0, "bottom": 120 } }
//
// Above `top` the backdrop is `from`, below `bottom` it's `to`. It costs no tiles or palettes:
// one colour per line, copied by its own DMA (one screen at a time has one: the main engine's
// if both ask).

#pragma once

#include "duality/nodes/2d/screen_effect.h"

/// The backdrop fading from one colour to another down the screen, a colour per line: skies, sunsets, the
/// deep sea. The child of a ScreenEnvironment.
class GradientEffect : public ScreenEffect
{
    DL_NODE(GradientEffect, ScreenEffect)

public:
    /// The colour at the top line (and above it).
    Color from = Color::rgb(4, 8, 20);
    /// The colour at the bottom line (and below it).
    Color to = Color::rgb(28, 16, 8);
    /// The line where the fade starts (0..191).
    /// @range 0 192
    int top = 0;
    /// The line where it ends (1..192).
    /// @range 0 192
    int bottom = 192;

    void line(Engine engine, int y, ScreenLine &line) const override;
};

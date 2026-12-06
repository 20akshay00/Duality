// GradientEffect: the backdrop (where nothing is drawn) fading from one colour to another down
// the screen, a colour per line (docs/learning/compositor.html, section 3): skies, sunsets, the deep sea.
// A ScreenEffect: the child of a ScreenEnvironment (its screens).
//
//     { "name": "Sky", "type": "GradientEffect", "parent": "Look",
//       "props": { "from": "#203070", "to": "#ff9040", "top": 0, "bottom": 120 } }
//
// Above `top` the backdrop is `from`, below `bottom` it's `to`. It costs no tiles or palettes:
// one colour per line, copied by its own DMA (one screen at a time has one: the main engine's
// if both ask).

#pragma once

#include "duality/nodes/2d/effects/screen_effect.h"

/// The backdrop fading from one colour to another down the screen, a colour per line: skies, sunsets, the
/// deep sea. The child of a ScreenEnvironment.
///
/// The backdrop is the colour the DS shows where no layer or sprite draws a pixel. This effect gives each
/// line (one row of pixels; a screen has 192) its own backdrop colour, so the empty parts of a screen
/// become a gradient without using tiles, palettes or a background layer. For one plain colour use the
/// `ScreenEnvironment`'s `backdrop` instead; for anything else per line, write a `ScreenEffect`.
///
/// Make it the child of a `ScreenEnvironment`; it applies to that node's screens. Above line `top` the
/// backdrop is `from`, below line `bottom` it is `to`, and between them it blends evenly. The colours are
/// properties, so a tween can turn a day sky into dusk:
///
///     createTween().tweenProperty(*getNode<GradientEffect>("Look/Sky"), "to", Color::rgb(4, 4, 12), 120);
///
/// Only one screen at a time can have a backdrop that changes per line: if both ask, the main engine's
/// (the top screen, unless the screens are swapped) gets it and the resource monitor counts the other.
/// It shows only where nothing else is drawn, and behind a `PerspectiveEffect` floor's `fog`, which fades
/// the floor into it with distance.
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

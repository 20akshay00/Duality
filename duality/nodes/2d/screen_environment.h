// ScreenEnvironment: how a whole screen looks (Godot's WorldEnvironment, for one DS screen):
// its brightness, a fade of chosen layers towards black or white, a tint over every colour
// on it, a mosaic, the colour where nothing is drawn, and the echo (display capture: moving
// things leave fading trails).
//
//     { "name": "Night", "type": "ScreenEnvironment", "parent": ".",
//       "props": { "tint": "#8090ff", "fade": -6 } }
//
// Its properties are applied every frame while it is in the tree, so they can be tweened
// (createTween().tweenProperty(env, "fade", -16, 30)). When it leaves the tree (or its scene
// does), its screens go back to normal. One per screen: a second on the same screen
// overrides the first. A transition's fade and mosaic go on top of these.
//
// Costs nothing per frame on the DS but the tint: changing it uploads the screen's palettes
// again (a few KB). The echo is the main engine's only (docs/compositor.html, section 4):
// while it's on, that engine's sprites have 64 KB of VRAM.

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/object/node.h"
#include "duality/nodes/2d/sprite2d.h" // Screens

/// How a whole screen looks: brightness, a fade towards black or white, a tint over all its colours, a
/// mosaic, the backdrop colour and the echo (trails). Like Godot's WorldEnvironment, one per screen.
class ScreenEnvironment : public Node
{
    DL_NODE(ScreenEnvironment, Node)

public:
    /// Which screens it applies to (a one-screen scene: its own).
    Screens screens = Screens::Both;
    /// The whole screen, text and all, towards black (-16) or white (16); 0: as drawn.
    /// @range -16 16
    int brightness = 0;
    /// Images, sprites and the backdrop towards black (negative) or white (positive), -16..16. Text stays
    /// readable unless fadeLabels. A window can keep a region out of it (ScreenWindow's effects).
    /// @range -16 16
    int fade = 0;
    /// Whether the fade applies to Labels too.
    bool fadeLabels = false;
    /// Every colour on the screen multiplied by this one (white: as they are). Night, an alarm, a flash.
    Color tint = Color::white();
    /// Pixelates everything on the screen into blocks of this many pixels a side (1: off).
    /// @range 1 16
    int mosaic = 1;
    /// The colour where nothing is drawn. Transparent (alpha 0): the game's (render::setBackdrop).
    Color backdrop = Color(0, 0);
    /// Trails: how much of the last picture stays each frame, in sixteenths (0: off, 15: long trails). The
    /// main engine's screen only; its sprites then have 64 KB of VRAM, not 128.
    /// @range 0 15
    int echo = 0;

    // Whether it applies to that engine's screen (a one-screen scene's: its own).
    bool appliesTo(Engine engine) const;

protected:
    void engineProcess() override;
    void engineExitTree() override;
};

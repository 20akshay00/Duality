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
// again (a few KB). The echo is the main engine's only (docs/learning/compositor.html, section 4):
// while it's on, that engine's sprites have 64 KB of VRAM.

#pragma once

#include "duality/core/color.h"
#include "duality/nodes/2d/canvas/sprite2d.h" // Screens
#include "duality/nodes/object/node.h"

/// How a whole screen looks: brightness, a fade towards black or white, a tint over all its colours, a
/// mosaic, the backdrop colour and the echo (trails). One per screen.
///
/// Use it for a look that covers the whole screen: night (a blue `tint`), a dimmed playfield under a
/// pause menu (`fade`), a hit flash (`brightness`), a pixelated dream (`mosaic`). `brightness` fades
/// everything, text included; `fade` fades the images, sprites and backdrop (the colour where nothing is
/// drawn) but leaves Labels readable unless `fadeLabels` is on, and a `ScreenWindow` can keep a region out
/// of it. Its children can be `ScreenEffect`s, which vary the backdrop and fade line by line. On the screen
/// that shows 3D, its 3D group sets that picture's ambient light, fog, outlines and toon and highlight
/// colours.
///
/// Add one to a scene and set `screens`; its properties are applied every frame while it is in the tree, so
/// they can be tweened, and when it leaves the tree its screens go back to normal:
///
///     createTween().tweenProperty(*getNode<ScreenEnvironment>("Look"), "fade", -10, 20);
///
/// One per screen: a second on the same screen overrides the first, and a scene transition's fade and
/// mosaic go on top. Everything but the tint costs nothing per frame on the DS; changing the tint uploads
/// the screen's palettes again (a few KB). The echo uses display capture (copying the finished picture back
/// into video memory), which only the main engine has: it works on the top screen, or the bottom one while
/// the screens are swapped, and while it is on that screen's sprites have 64 KB of video memory instead of
/// 128. The echo's picture is one frame late. With 3D it blurs the moving 3D picture too (motion blur):
/// that needs the VRAM recipe "3DEcho", which keeps a bank free for it.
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
    /// Trails: how much of the last picture stays each frame, in sixteenths (0: off, 15: long trails).
    /// Top screen only (the bottom one while the screens are swapped); its sprites then have 64 KB, not 128.
    /// With 3D (motion blur) it needs the VRAM recipe "3DEcho".
    /// @range 0 15
    int echo = 0;

    // --- The 3D picture (the screen that has the 3D layer; docs/learning/3d.html, section 5h) ---
    /// Light that reaches every lit 3D surface whatever way it faces, added to the DirectionalLight3Ds'.
    /// @group 3D
    Color ambientLightColor = Color::rgb(8, 8, 8);
    /// What the 3D picture shows where no mesh is. Transparent (the default): the 2D layers and the
    /// backdrop behind show through.
    /// @group 3D
    Color clearColor = Color(0, 0);
    /// Fades 3D surfaces into fogLightColor with distance (materials can opt out).
    /// @group 3D
    bool fogEnabled = false;
    /// The fog's colour; its alpha fades the 3D picture's own see-through-ness too.
    /// @group 3D
    /// @showIf fogEnabled true
    Color fogLightColor = Color::rgb(20, 22, 26);
    /// Where the fog starts, in metres from the camera.
    /// @group 3D
    /// @showIf fogEnabled true
    fx12 fogDepthBegin = 10;
    /// Where the fog is complete, in metres from the camera.
    /// @group 3D
    /// @showIf fogEnabled true
    fx12 fogDepthEnd = 100;
    /// Draws a one-pixel outline round 3D shapes where they meet something else (cartoon edges).
    /// @group 3D
    bool edgeMarking = false;
    /// The outlines' colour (a script can give each group of 8 polygon IDs its own).
    /// @group 3D
    /// @showIf edgeMarking true
    Color edgeColor = Color(0);
    /// Smooths the 3D shapes' edges: solid shapes only (not see-through ones, lines or outlines).
    /// @group 3D
    bool antialiasing = false;
    /// Texture pixels this see-through or more are not drawn at all (0: off). One value for the whole
    /// picture: hard-edged leaves and fences without sorting.
    /// @group 3D
    /// @range 0 1
    fx12 alphaScissorThreshold = 0;
    /// Depth by distance (w) instead of z: precision spread evenly from near to far, better for large
    /// scenes, worse very close to the camera.
    /// @group 3D
    bool wBuffer = false;
    /// Toon materials: the colour of surfaces facing away from the light (dimmer than toonThreshold).
    /// @group 3D
    Color toonShadowColor = Color::rgb(16, 16, 16);
    /// Toon materials: the colour of surfaces facing the light.
    /// @group 3D
    Color toonLightColor = Color::white();
    /// Toon materials: the light level, 0..1, where shadow turns to light.
    /// @group 3D
    /// @range 0 1
    fx12 toonThreshold = fx12(1) / 2;
    /// Highlight materials: the colour added where the light is strongest.
    /// @group 3D
    Color highlightColor = Color::white();
    /// Highlight materials: the light level, 0..1, above which highlightColor is added.
    /// @group 3D
    /// @range 0 1
    fx12 highlightThreshold = fx12(3) / 4;

    // Whether it applies to that engine's screen (a one-screen scene's: its own).
    bool appliesTo(Engine engine) const;

protected:
    void engineProcess() override;
    void engineExitTree() override;
};

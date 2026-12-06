// ScreenWindow: a region of a screen with its own rules for what shows (docs/learning/compositor.html,
// section 2): one of the hardware's windows. Each screen has two shaped windows (WIN0, WIN1:
// rectangles, ellipses, any shape a line at a time) and the object window, whose shape is the
// opaque pixels of the sprites drawn as windows (Sprite2D::asWindow). Each region (inside each
// window, and outside all of them) chooses which layers show there and whether the colour
// effects (dim, brighten, alpha) apply there.
//
//     { "name": "Torch", "type": "ScreenWindow", "parent": "Player",
//       "props": { "shape": "Ellipse", "size": [96, 72], "outsideEffects": true } }
//     { "name": "Dark", "type": "ScreenEnvironment", "props": { "fade": -12 } } // all dark but the torch
//
// The windows go to the ScreenWindows on a screen in tree order: Rect and Ellipse take
// window 0, then window 1; Sprites takes the object window; more are left out (the
// resource monitor counts them). Where windows overlap, window 0 wins, then 1, then the
// object window. The first ScreenWindow on a screen sets what shows outside. The debug text
// shows everywhere. A transition's mask (iris, wipe, slide) takes the windows while it runs.
// A window is at most 255 pixels wide (a full-width rectangle leaves the last column out).
// Rotation and scale are ignored: the window is upright, `size` in screen pixels.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h" // Screens

/// The shape of a ScreenWindow.
enum class WindowShape : uint8_t
{
    /// A rectangle `size` wide and high, centred on the node.
    Rect,
    /// The ellipse that fills that rectangle.
    Ellipse,
    /// The opaque pixels of the sprites drawn as windows (Sprite2D `asWindow`) on the screen.
    Sprites,
};

DL_ENUM(WindowShape,
        DL_ENUM_VALUE(WindowShape, Rect),
        DL_ENUM_VALUE(WindowShape, Ellipse),
        DL_ENUM_VALUE(WindowShape, Sprites))

/// A region of the screen with its own rules: which layers show inside it and outside it, and where the
/// colour effects (dim, brighten, alpha) apply. Spotlights, fog banks, a lens, a split view.
///
/// A window is a hardware region of a screen with its own rules for what is drawn there. Each region
/// (inside each window, and outside all of them) chooses which layers show (the text layer of the
/// `Label`s, the front and back image layers, the sprites) and whether the colour effects apply: the dim
/// or brighten of the `ScreenEnvironment`'s `fade`, and alpha blending (translucency). A lantern in a dark
/// cave is an ellipse window whose inside is not dimmed, under a ScreenEnvironment that darkens the rest.
///
/// Place it like any node: it follows its parent and the camera, centred on the node, upright (rotation
/// and scale are ignored), `size` in screen pixels. `shape` is `Rect`, `Ellipse`, or `Sprites`, whose shape
/// is the opaque pixels of the sprites drawn as windows (`Sprite2D`'s `asWindow`). The Inside properties
/// (`insideLabels` to `insideEffects`) set its own region; the Outside properties of the first ScreenWindow
/// on a screen set what shows outside all of them. Its size can change every frame, to make a light
/// flicker:
///
///     auto *lantern = getNode<ScreenWindow>("Wanderer/Lantern");
///     lantern->size = Vector2{96, 72} * keep;   // keep: an fx12, 1 = full light
///
/// Each screen has two shaped windows and one made of sprites. They go to the ScreenWindows on a screen in
/// tree order: `Rect` and `Ellipse` take window 0, then window 1; `Sprites` takes the sprite window; more
/// are left out, and the resource monitor counts them. Where windows overlap, window 0 wins, then 1, then
/// the sprite window. A window is at most 255 pixels wide (a full-width rectangle leaves the last column
/// out), and a transition's mask (iris, wipe, slide) takes the windows while it runs.
class ScreenWindow : public Node2D
{
    DL_NODE(ScreenWindow, Node2D)

public:
    /// Its shape: a rectangle or an ellipse centred on the node, or the sprites drawn as windows.
    WindowShape shape = WindowShape::Rect;
    /// The rectangle's (or the ellipse's) width and height in screen pixels, centred on the node.
    Vector2 size{64, 64};
    /// Which screens it is on.
    Screens screens = Screens::Both;

    /// Inside it, the Labels (text) show.
    /// @group Inside
    bool insideLabels = true;
    /// Inside it, the front image layer shows.
    /// @group Inside
    bool insideFront = true;
    /// Inside it, the back image layer shows.
    /// @group Inside
    bool insideBack = true;
    /// Inside it, the sprites show.
    /// @group Inside
    bool insideSprites = true;
    /// Inside it, the colour effects (dim, brighten, alpha blending) apply.
    /// @group Inside
    bool insideEffects = false;

    /// Outside all windows, the Labels show (the first ScreenWindow on the screen decides).
    /// @group Outside
    bool outsideLabels = true;
    /// Outside all windows, the front image layer shows.
    /// @group Outside
    bool outsideFront = true;
    /// Outside all windows, the back image layer shows.
    /// @group Outside
    bool outsideBack = true;
    /// Outside all windows, the sprites show.
    /// @group Outside
    bool outsideSprites = true;
    /// Outside all windows, the colour effects apply.
    /// @group Outside
    bool outsideEffects = true;

    // Engine: the rules as WININ / WINOUT bits (window_rule; the debug text always shows).
    uint8_t insideRule() const;
    uint8_t outsideRule() const;
};

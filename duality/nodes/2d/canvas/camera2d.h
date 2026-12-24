// Camera2D: what part of the world each screen shows (docs/learning/tilemaps.html,
// section 3). What doesn't scroll, or scrolls slower: CanvasLayer
// (canvas_layer.h) and Parallax2D (parallax2d.h).
//
// Without a camera a screen shows the fixed layout: world y 0..192 on the top
// screen, 256..448 on the bottom one (ScreenLayout). A Camera2D moves that view:
//
//   screens = Both     the two screens as one tall window (with the 64 px gap);
//                      the camera is at the middle of the top screen (the window's
//                      middle is the gap); offset (0, 256) follows on the bottom one
//   screens = Top/Bottom  that screen alone, the camera at its middle
//
// The camera follows its parent (it is a child of the player, say): its global
// position, then, in order, the drag margins (the target moves within a box
// before the camera follows), smoothing (a fraction of the remaining distance
// each frame), the offset (shake) and the limits (the view stays inside them).
// The view moves in whole pixels. With several enabled cameras on a screen, the
// one that entered the tree last is used.
//
// The SceneTree updates its cameras once per frame after propagate(), so the view
// follows where things are this frame (SceneTree::updateCameras).
//
// What doesn't scroll: the descendants of a CanvasLayer (a HUD, menus: GUI
// controls belong in one on a screen with a camera, as touch is in screen
// pixels), and Labels everywhere (all of a screen's text is on one layer, which
// doesn't scroll; text in the world is for later). A Parallax2D's descendants
// scroll at scrollScale times the camera's scroll (0.5: half as fast, far away).

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h" // Screens
#include "duality/platform/display_state.h"

/// Moves the view: what part of the world a screen shows, centred on the camera.
///
/// Make it a child of what it follows (the player). With screens Both, the two screens are one tall
/// window with the 64 pixel gap, the camera at the middle of the top screen. The last enabled camera to
/// enter the tree is used.
///
/// Without a camera each screen shows a fixed part of the world. Use one to scroll a level larger than the
/// screens. What must stay put goes under a `CanvasLayer` (a HUD, menus), far scenery under a
/// `Parallax2D`, and `Label`s never scroll (a `WorldLabel2D` does). There is no zoom.
///
/// Put the camera under the player and set `limitLeft`, `limitTop`, `limitRight` and `limitBottom` to the
/// level's edges. Each frame it takes its global position, then applies the drag margins (the player
/// moves within a box before the view follows), smoothing, `offset` and the limits. A shake:
///
///     camera->offset = Vector2{3, 0};                                     // on a hit
///     createTween().tweenProperty(*camera, "offset", Vector2{0, 0}, 12);  // settles over 12 frames
///
/// Call `resetSmoothing()` after a teleport, so the view jumps instead of gliding there.
///
/// With `screens` Both, the two screens are one window 256 pixels wide, with the 64-pixel gap between
/// them counted as world that isn't shown; the camera sits at the middle of the top screen, and an
/// `offset` of (0, 256) follows on the bottom one instead. With Top and Bottom, each screen can have its
/// own camera, or none. The view moves in whole pixels.
class Camera2D : public Node2D
{
    DL_NODE(Camera2D, Node2D)

public:
    /// Which screens it moves: Both (one tall view across both), Top or Bottom alone.
    Screens screens = Screens::Both;
    /// Whether it moves the view.
    bool enabled = true;
    /// Added to the view's position after smoothing, before the limits, in pixels (screen shake).
    Vector2 offset;

    /// The view's edges stay within these, in world pixels (the defaults don't limit). A view larger
    /// than the limits is centred between them.
    /// @group Limits
    int limitLeft = -100000, limitTop = -100000, limitRight = 100000, limitBottom = 100000;

    /// Drag margins, horizontally and vertically: the target moves freely within part of the view
    /// before the camera follows.
    /// @group Drag
    bool dragHorizontalEnabled = false, dragVerticalEnabled = false;
    /// How far the target may move from the middle before the camera follows, as a share of the way to
    /// that edge (0.2: a fifth).
    /// @range 0 1 0.05
    /// @group Drag
    fx12 dragLeftMargin = 0.2_fx, dragTopMargin = 0.2_fx, dragRightMargin = 0.2_fx, dragBottomMargin = 0.2_fx;

    /// Whether the camera eases toward its target instead of jumping there.
    /// @group Smoothing
    bool positionSmoothingEnabled = false;
    /// With smoothing: the share of the remaining distance covered each frame (0.15: 15%; 1: no
    /// smoothing).
    /// @range 0.01 1 0.01
    /// @group Smoothing
    fx12 positionSmoothingSpeed = 0.15_fx;

    /// The middle of the view in world pixels (whole), as of the last update (once per frame).
    ///
    /// With screens Both it is the middle of the tall window, in the gap between the screens. It differs
    /// from the camera's position while smoothing, drag margins, offset or limits move the view.
    Vector2 screenCenter() const { return center_; }
    // Where the view's top-left corner is on a screen it covers (world pixels).
    Vector2 viewOrigin(Engine engine, const ScreenLayout &layout) const;
    bool covers(Engine engine) const { return enabled && includes(screens, engine); }

    /// Makes the next update jump straight to the target, without smoothing (after a teleport or a
    /// respawn).
    void resetSmoothing() { fresh_ = true; }

    // Whether the view has been worked out since the camera entered the tree (at the end of its first
    // frame): until then screenCenter() and viewOrigin() mean nothing.
    bool placed() const { return placed_; }

    // The SceneTree's per-frame step (and tests').
    void updateView(const ScreenLayout &layout);

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    Vector2 halfView(const ScreenLayout &layout) const;

    Vector2 dragged_, smoothed_, center_;
    bool fresh_ = true;
    bool placed_ = false;
};

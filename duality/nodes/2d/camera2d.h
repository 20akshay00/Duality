// Camera2D, CanvasLayer, Parallax2D: what part of the world each screen shows
// (docs/tilemaps.html, section 3).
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

#include "duality/nodes/2d/node2d.h"
#include "duality/nodes/2d/sprite2d.h" // Screens
#include "duality/platform/display_state.h"

class Camera2D : public Node2D
{
    DL_NODE(Camera2D, Node2D)

public:
    Screens screens = Screens::Both;
    bool enabled = true;
    Vector2 offset; // added after smoothing, before the limits (shake)

    // The view's edges stay within these (world pixels); the defaults don't limit.
    int limitLeft = -100000, limitTop = -100000, limitRight = 100000, limitBottom = 100000;

    // Drag margins: the target moves freely within this part of the view's half
    // size (0.2: a fifth of the way to the edge) before the camera follows.
    bool dragHorizontalEnabled = false, dragVerticalEnabled = false;
    fx12 dragLeftMargin = 0.2_fx, dragTopMargin = 0.2_fx, dragRightMargin = 0.2_fx, dragBottomMargin = 0.2_fx;

    // Smoothing: each frame the camera covers this fraction of the distance left.
    bool positionSmoothingEnabled = false;
    fx12 positionSmoothingSpeed = 0.15_fx;

    // The middle of the whole view (with Both: of the tall window, in the gap), as of
    // the last update (world pixels, whole).
    Vector2 screenCenter() const { return center_; }
    // Where the view's top-left corner is on a screen it covers (world pixels).
    Vector2 viewOrigin(Screen screen, const ScreenLayout &layout) const;
    bool covers(Screen screen) const { return enabled && includes(screens, screen); }

    void resetSmoothing() { fresh_ = true; } // the next update jumps to the target

    // The SceneTree's per-frame step (and tests').
    void updateView(const ScreenLayout &layout);

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    Vector2 halfView(const ScreenLayout &layout) const;

    Vector2 dragged_, smoothed_, center_;
    bool fresh_ = true;
};

// Its descendants are in screen space: no camera moves them.
class CanvasLayer : public Node
{
    DL_NODE(CanvasLayer, Node)
};

// Its descendants scroll at scrollScale times the camera's scroll.
class Parallax2D : public Node2D
{
    DL_NODE(Parallax2D, Node2D)

public:
    Vector2 scrollScale{1, 1};
};

// ScreenAnchor2D: a Node2D that puts itself, each frame, where a 2D or 3D node shows on the screen,
// so its children (a speech bubble, a name tag, an arrow) stay with that node (docs/dialogue-plan.md,
// D2b). The SceneTree moves it after the frame's transforms are known (updateCameras) and works out
// its subtree again, so it never trails its target by a frame.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/node_ref.h"

struct ScreenLayout;
class SceneTree;

/// Keeps its children where another node shows on the screen: a speech bubble over a character, a
/// name tag, an arrow over a goal. The target is a 2D node, or a 3D node seen through the current
/// `Camera3D`.
///
/// For a 2D target, a child of the target with a position is simpler, if the bubble may share the
/// target's flip, fade and draw order. Use the anchor for a 3D target, for a bubble in a `CanvasLayer`
/// above the world, or to keep it on the screen.
///
///     { "name": "Bubble", "type": "ScreenAnchor2D", "parent": "Hud",
///       "props": { "target": "../World/Hero", "offset": [0, -40], "keepOnScreen": true } }
///     { "name": "Frame", "type": "NinePatchRect", "parent": "Hud/Bubble", ... }
///
/// Each frame, after every `process()` and every move, it takes the place on the screen where its
/// target is, plus `offset`; its children follow. It sets its own position: don't move it from code.
/// With `keepOnScreen` it stays `screenMargin` pixels inside the screen's edges, so a bubble near an
/// edge stays whole.
///
/// For a 3D target, put the anchor under a `CanvasLayer`: the 3D picture doesn't scroll with a
/// `Camera2D`. While the 3D target is behind the camera, or there is no current camera, the anchor
/// hides itself (`visible` false), and shows again when the target comes back into view.
class ScreenAnchor2D : public Node2D
{
    DL_NODE(ScreenAnchor2D, Node2D)

public:
    /// The node it follows: a Node2D, or a Node3D. Empty: it stays where it is.
    NodeRef<Node> target;
    /// Pixels from the target's place on the screen (above a head: a negative y).
    Vector2 offset;
    /// Stays `screenMargin` pixels inside the screen's edges, however far off the screen the target is.
    bool keepOnScreen = false;
    /// How far inside the screen's edges it stays, in pixels: x from the left and right, y from the top
    /// and bottom. Half a bubble's size keeps all of it on the screen.
    /// @showIf keepOnScreen true
    Vector2 screenMargin = {8, 8};

    // The SceneTree's step after propagate(): takes the target's place. False if nothing moved
    // (no target), so its subtree needs no new transforms.
    bool follow(const SceneTree &tree, const ScreenLayout &layout);

    ScreenAnchor2D *nextAnchor = nullptr; // the SceneTree's list of anchors in the tree

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    bool hiddenByAnchor_ = false; // hid itself (a 3D target out of view): shows itself again
};

// VisibleOnScreenNotifier2D: a box that tells when it comes into view and when it leaves, as in Godot.
// The SceneTree checks every one once a frame (updateScreenNotifiers), after the cameras and the
// overlap pass, so a bullet freed by screenExited is gone the same frame.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

/// Tells when a place in the world comes into view, and when it leaves: put an enemy to sleep until the
/// camera reaches it, free a bullet once it has flown off the screen.
///
/// Add it as a child of the thing to watch, and make `size` cover that thing's picture. It draws nothing.
/// The signals are usually connected in the scene file:
///
///     { "name": "OnScreen", "type": "VisibleOnScreenNotifier2D", "parent": ".", "props": { "size": [16, 16] } }
///     "connections": [ { "from": "OnScreen", "signal": "screenExited", "to": ".", "method": "leave" } ]
///
///     void leave() { queueFree(); }   // in the bullet's script
///
/// The box is checked once a frame, after everything has moved, against what each screen shows through
/// its `Camera2D`. In a scene for both screens, either screen counts, and the box is out of view while
/// it is wholly in the gap between them.
///
/// It starts out of view: one that is in view from the start sends `screenEntered` on its first frame,
/// and one that never comes into view sends nothing. Only the place counts. A hidden node, or one behind
/// something else, is still in view.
///
/// While the game is paused the signals wait, unless the node's `processMode` lets it run. So put an
/// enemy to sleep by turning off what it does, not with `processMode` `Disabled` on a parent of the
/// notifier: that stops the notifier as well, and nothing would wake the enemy.
class VisibleOnScreenNotifier2D : public Node2D
{
    DL_NODE(VisibleOnScreenNotifier2D, Node2D)

public:
    /// The box's width and height in pixels, centred on the node. The node's scale and rotation don't
    /// change it.
    Vector2 size = {16, 16};

    /// Some of the box came into view.
    Signal<> screenEntered;
    /// The last of the box left the view. Not sent when the node leaves the tree.
    Signal<> screenExited;

    /// Whether some of the box is in view, as of the last frame's check.
    bool isOnScreen() const { return onScreen_; }

protected:
    void engineEnterTree() override;
    void engineExitTree() override;

private:
    friend class SceneTree; // its list, and the check

    VisibleOnScreenNotifier2D *nextNotifier_ = nullptr; // the SceneTree's list of those in the tree
    bool onScreen_ = false;
    bool underCanvasLayer_ = false; // cameras don't move it (as of entering the tree)
};

// PathFollow3D: a node placed on its parent Path3D's curve, `progress` units along it (Godot's). The
// 3D twin of PathFollow2D: it sets its own position (and rotation, with `rotates`) once a frame, after
// every process(), in propagate().

#pragma once

#include "duality/nodes/3d/node3d.h"

/// Places itself on its parent `Path3D`'s curve, `progress` world units along it; its children move with
/// it.
///
/// Put a cart, a flying enemy or a `Camera3D` under a follower, then move `progress` from a script or a
/// tween:
///
///     follow->progress += fx12(0.05);                                        // 3 units a second
///     createTween().tweenProperty(*follow, "progress", follow->pathLength(), 120);
///
/// With `loop`, progress wraps around at the ends (round and round on a `closed` path); without it, the
/// follower stops at the ends. With `rotates`, it turns so its forward (-z) points the way the curve
/// runs, with its up as close to `up` as it can be; where the curve runs straight along `up` it keeps the
/// rotation it had. Its position and rotation are set from progress once a frame, after every
/// `process()`; setting them yourself has no effect. Outside a `Path3D` it stays where it is.
class PathFollow3D : public Node3D
{
    DL_NODE(PathFollow3D, Node3D)

public:
    /// How far along the parent path's curve it is, in world units. With `loop` it wraps into 0 up to
    /// the path's length; without, it is held at the ends.
    fx12 progress = 0;
    /// Wrap around at the ends of the path (true), or stop at them (false).
    bool loop = true;
    /// Turn so forward (-z) points the way the path runs at `progress`; false keeps the rotation as it is.
    bool rotates = true;
    /// The direction the follower's up leans towards when `rotates`, in the path's space. Usually up
    /// (0, 1, 0).
    Vector3 up = Vector3::UP;

    /// The length of the parent path in world units; 0 outside a `Path3D`.
    fx12 pathLength() const;
    /// `progress` as a fraction of the path's length, 0 to 1; 0 outside a `Path3D`.
    fx12 progressRatio() const;
    /// Sets `progress` to a fraction of the path's length (0: the start, 1: the end).
    void setProgressRatio(fx12 ratio);

protected:
    InheritedState propagate(InheritedState fromParent) override;
};

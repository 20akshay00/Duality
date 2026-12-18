// PathFollow2D: a node placed on its parent Path2D's curve, `progress` pixels along it (Godot's).
// It sets its own position (and rotation, with `rotates`) once a frame, after every process(), in
// propagate(): a script or tween that changes progress during the frame moves it the same frame.

#pragma once

#include "duality/nodes/2d/canvas/node2d.h"

/// Places itself on its parent `Path2D`'s curve, `progress` pixels along it; its children move with it.
///
/// Put an enemy or a platform under a follower, then move `progress` from a script or a tween:
///
///     follow->progress += 2;                                                 // 2 px a frame
///     createTween().tweenProperty(*follow, "progress", follow->pathLength(), 120);
///
/// With `loop`, progress wraps around at the ends, so on a `closed` path a patrol goes round and round;
/// without it, the follower stops at the ends. With `rotates`, it turns to face the way the curve runs
/// (rotation 0 faces right). Its position and rotation are set from progress once a frame, after every
/// `process()`; setting them yourself has no effect. Outside a `Path2D` it stays where it is. Costs a
/// division and a few multiplications a frame.
class PathFollow2D : public Node2D
{
    DL_NODE(PathFollow2D, Node2D)

public:
    /// How far along the parent path's curve it is, in pixels. With `loop` it wraps into 0 up to the
    /// path's length; without, it is held at the ends.
    fx12 progress = 0;
    /// Wrap around at the ends of the path (true), or stop at them (false).
    bool loop = true;
    /// Turn to face the way the path runs at `progress` (rotation 0 faces right); false keeps the
    /// rotation as it is.
    bool rotates = true;

    /// The length of the parent path in pixels; 0 outside a `Path2D`.
    fx12 pathLength() const;
    /// `progress` as a fraction of the path's length, 0 to 1; 0 outside a `Path2D`.
    fx12 progressRatio() const;
    /// Sets `progress` to a fraction of the path's length (0: the start, 1: the end).
    void setProgressRatio(fx12 ratio);

protected:
    InheritedState propagate(InheritedState fromParent) override;
};

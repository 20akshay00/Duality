#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"

/// Follows `target` a little behind it each frame and turns about it while L or R is held, carrying
/// the camera on a SpringArm3D child.
class CameraRig : public Node3D
{
    DL_NODE(CameraRig, Node3D)

public:
    /// What it follows.
    NodeRef<Node3D> target;
    /// How much of the way to the target it closes each frame (1: at once).
    /// @range 0.02 1 0.02
    fx12 follow = 0.15;
    /// How fast it turns while L or R is held, in binary radians a frame (32768 = one turn; 220 is 2.4
    /// degrees).
    int turnSpeed = 220;

    void ready() override
    {
        if (target)
            position = target->position;
    }

    void process() override
    {
        if (input::held("camera_left"))
            rotation.y = (rotation.y + turnSpeed) & 0x7FFF;
        if (input::held("camera_right"))
            rotation.y = (rotation.y - turnSpeed) & 0x7FFF;
        if (target)
            position += (target->position - position) * follow;
    }
};

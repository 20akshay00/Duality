// The play scene's camera rig (scenes/play.scene.json): it follows the wizard, easing towards it so small
// hops don't shake the picture, and L / R turn it about the wizard. The Camera3D is its child, behind and
// above. The wizard moves relative to the way this rig faces (source/wizard_player.h).

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"

/// Follows `target` (easing towards it) and turns about it with L and R, carrying its camera child.
class CameraRig : public Node3D
{
    DL_NODE(CameraRig, Node3D)

public:
    /// What it follows.
    NodeRef<Node3D> target;
    /// How far it turns each frame L or R is held, in binary radians (32768 = one turn; 256 is 2.8 degrees).
    int turnSpeed = 256;
    /// How much of the way to the target it closes each frame (1: at once).
    /// @range 0.05 1 0.05
    fx12 follow = 0.2;

    void ready() override
    {
        if (target)
            position = target->position;
    }

    void process() override
    {
        const int turn = (input::held("camera_left") ? turnSpeed : 0) - (input::held("camera_right") ? turnSpeed : 0);
        rotation.y = (rotation.y + turn) & 0x7FFF;
        if (target)
            position = position + (target->position - position) * follow;
    }
};

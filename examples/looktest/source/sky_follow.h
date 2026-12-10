// The sky dome's holder (scenes/look.scene.json): it stays where the current camera is, without turning,
// so the dome (models/sky_blender.py, 20 m from its middle) always surrounds the camera and each direction
// shows what lies that way in the panorama.

#pragma once

#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/3d/node3d.h"

/// Keeps its position on the camera named by `camera` (a path from this node), never its turn: for a sky
/// dome or anything else that must look infinitely far away.
class SkyFollow : public Node3D
{
    DL_NODE(SkyFollow, Node3D)

public:
    /// The camera to stay on, as a path from this node.
    const char *camera = "../Rig/Camera";

    void process() override
    {
        // The camera's place as of the end of the last frame: one frame late, a few centimetres at most,
        // which a sky 20 m away doesn't show.
        position = getNode<Camera3D>(camera)->globalPosition();
    }
};

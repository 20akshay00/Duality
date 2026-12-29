// The rail scene's rider (scenes/rail.scene.json, F4): a PathFollow3D that moves along its Path3D
// every frame, turning to face the way the track runs. Start: the next scene.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/paths/path_follow3d.h"
#include "duality/nodes/tree/scene_tree.h"

/// Rides its parent path round and round, `speed` metres a frame; Start goes to `nextScene`.
class RailRider : public PathFollow3D
{
    DL_NODE(RailRider, PathFollow3D)

public:
    /// How far it moves along the path each frame, in metres (0.04 is 2.4 m/s).
    /// @range 0 0.5 0.005
    fx12 speed = fx12(0.04);
    /// The scene Start goes to.
    const char *nextScene = "raw";

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene(nextScene);
        progress += speed;
    }
};

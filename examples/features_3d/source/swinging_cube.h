// A cube that swings from side to side and turns (scenes/backdrop.scene.json): two looping tweens, one
// moving it along x and back, one turning it. Start goes to the cube scene.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"

/// A mesh that swings from side to side along x while it turns.
class SwingingCube : public MeshInstance3D
{
    DL_NODE(SwingingCube, MeshInstance3D)

public:
    /// How far it swings each side of where it starts, in metres.
    fx12 reach = 2;
    /// How many frames one swing from side to side takes (60 frames: a second).
    int swingFrames = 150;

    void ready() override
    {
        const Vector3 home = position;
        position.x = home.x - reach;
        Tween &swing = createTween().setLoops();
        swing.tweenProperty(*this, "position", Vector3{home.x + reach, home.y, home.z}, swingFrames)
            .setTrans(Trans::Sine);
        swing.tweenProperty(*this, "position", Vector3{home.x - reach, home.y, home.z}, swingFrames)
            .setTrans(Trans::Sine);
        createTween().setLoops().tweenMethod<&SwingingCube::setTurn>(this, 0, 32768, 240);
    }

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene("cube");
    }

    /// Turns the mesh about its vertical axis, in binary radians (32768: a full turn).
    void setTurn(int turn) { rotation.y = turn & 0x7FFF; }
};

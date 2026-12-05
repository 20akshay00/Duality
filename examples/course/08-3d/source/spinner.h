// A mesh that turns about its vertical axis for ever (scenes/stage.scene.json): a looping tween
// that sets the turn every frame, from none to a full turn.

#pragma once

#include "duality/nodes/3d/mesh_instance3d.h"
#include "duality/nodes/tree/tween.h"

/// A mesh that keeps turning about its own vertical axis.
class Spinner : public MeshInstance3D
{
    DL_NODE(Spinner, MeshInstance3D)

public:
    /// How many frames one full turn takes (60 frames: a second).
    int turnFrames = 300;

    void ready() override
    {
        createTween().setLoops().tweenMethod<&Spinner::setTurn>(this, 0, 32768, turnFrames);
    }

    /// Turns the mesh about its vertical axis, in binary radians (32768: a full turn).
    void setTurn(int turn) { rotation.y = turn & 0x7FFF; }
};

// A node that turns its children about its vertical axis for ever: a looping tween that sets the turn
// every frame, from none to a full turn.

#pragma once

#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/tween.h"

/// Keeps turning about its own vertical axis, and its children with it.
class Turntable : public Node3D
{
    DL_NODE(Turntable, Node3D)

public:
    /// How many frames one full turn takes (60 frames: a second).
    int turnFrames = 600;

    void ready() override
    {
        createTween().setLoops().tweenMethod<&Turntable::setTurn>(this, 0, 32768, turnFrames);
    }

    /// Turns the node about its vertical axis, in binary radians (32768: a full turn).
    void setTurn(int turn) { rotation.y = turn & 0x7FFF; }
};

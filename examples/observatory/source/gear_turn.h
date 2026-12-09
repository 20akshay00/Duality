// A wheel of the clock tower (scenes/tower_world.scene.json): a gear or a clock hand from models/,
// turned about its own z axis by the Clockwork above it. It has no tween of its own: a scene has dozens
// of wheels, more than the tween pool holds, and wheels that mesh must keep their ratio exactly.

#pragma once

#include "duality/nodes/3d/node3d.h"

/// Turns its children (a gear, a clock hand) about its own z axis, the axis a gear's face looks along.
/// A `Clockwork` above it in the tree drives it.
class GearTurn : public Node3D
{
    DL_NODE(GearTurn, Node3D)

public:
    /// How many frames one full turn takes (60 frames: a second). Positive turns anticlockwise as seen
    /// from in front, negative clockwise. The Clockwork's `loopFrames` must be a whole number of turns.
    int turnFrames = 960;
    /// The angle it starts at, in degrees (anticlockwise as seen from in front).
    int startAngle = 0;

    /// Sets the turn for `frame` frames after the start.
    void showFrame(int frame)
    {
        // 64 bits: frame x 32768 passes 2^31 after 65536 frames.
        const int64_t turn = int64_t(frame) * 32768 / turnFrames;
        rotation.z = int((int64_t(startAngle) * 32768 / 360 + turn) & 0x7FFF);
    }
};

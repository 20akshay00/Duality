// The camera's rail in act 1 (scenes/tower_top.scene.json, tower_bottom.scene.json): rises up the
// middle of the tower while turning, then tilts up to the dome. Each screen's scene has its own rig
// with the same settings, so the two cameras move together: one eye, the top camera tilted up and the
// bottom one down by half their field of view, so the two pictures meet at the screens' edge.

#pragma once

#include "duality/core/math/scalar/easing.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/tree/tween.h"

/// Rises to `riseTo` while turning by `turnDegrees`, then tilts up by `tiltDegrees`, carrying its
/// children (the camera) with it. Starts when the scene starts.
class TowerRise : public Node3D
{
    DL_NODE(TowerRise, Node3D)

public:
    /// The height it rises to, in metres.
    fx12 riseTo = 21;
    /// How many frames the rise takes (60 frames: a second).
    int riseFrames = 2040;
    /// How far it turns about the vertical while rising, in degrees (positive: to the left).
    int turnDegrees = 160;
    /// How far it tilts up at the top, in degrees.
    int tiltDegrees = 50;
    /// How many frames the tilt takes.
    int tiltFrames = 300;

    void ready() override
    {
        const int turn = turnDegrees * 32768 / 360;
        Tween &t = createTween();
        t.tweenProperty(*this, "position", Vector3{position.x, riseTo, position.z}, riseFrames)
            .setTrans(Trans::Sine)
            .setEase(Ease::InOut);
        t.parallel()
            .tweenProperty(*this, "rotation", EulerAngles{0, turn, 0}, riseFrames)
            .setTrans(Trans::Sine)
            .setEase(Ease::InOut);
        t.tweenProperty(*this, "rotation", EulerAngles{tiltDegrees * 32768 / 360, turn, 0}, tiltFrames)
            .setTrans(Trans::Sine)
            .setEase(Ease::InOut);
    }
};

#pragma once

#include "duality/nodes/3d/paths/path_follow3d.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// The wisp: drifts round its Path3D, catches the lamplighter it touches, and is pushed back along the
/// path by a flare.
class Wisp : public PathFollow3D
{
    DL_NODE(Wisp, PathFollow3D)

public:
    /// How fast it drifts along the path, in metres per frame (0.02 is 1.2 m/s).
    /// @range 0 0.1 0.002
    fx12 speed = 0.02;
    /// How far back along the path a flare pushes it, in metres.
    /// @range 0 10 0.25
    fx12 pushBack = 3;
    /// How long it stays harmless after a flare, in frames (60 a second).
    int scaredFrames = 120;
    /// The area that touches the lamplighter.
    NodeRef<Area3D> touch;
    /// Emitted when it touches the lamplighter, unless a flare has scared it.
    Signal<> caughtPlayer;

    void ready() override
    {
        if (touch)
            touch->bodyEntered.connect<&Wisp::onTouch>(this);
    }

    void process() override
    {
        if (!scared_)
            progress += speed;
    }

    /// Pushes it back along the path, harmless until `scaredFrames` have passed.
    void flare()
    {
        if (scared_)
            return;
        scared_ = true;
        Tween &t = createTween();
        t.tweenProperty(*this, "progress", progress - pushBack, 30).setTrans(Trans::Cubic).setEase(Ease::Out);
        t.tweenInterval(scaredFrames - 30);
        t.tweenCallback<&Wisp::calm>(this);
    }

    /// True while a flare keeps it harmless.
    bool scared() const { return scared_; }

private:
    void onTouch(PhysicsBody3D &)
    {
        if (!scared_)
            caughtPlayer.emit();
    }

    void calm() { scared_ = false; }

    bool scared_ = false;
};

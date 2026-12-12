// A robot that walks to and fro (scenes/sprites.scene.json): an AnimatedSprite3D playing its art's Walk,
// moved by a looping tween and turned at each end to face the way it goes. The turn, not flipH, says
// where it faces, so from whichever side the camera looks it walks forwards.

#pragma once

#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/sprites/animated_sprite3d.h"
#include "duality/nodes/tree/tween.h"

/// Walks from where it starts to `path` away and back, forever, facing the way it goes.
class PacingSprite : public AnimatedSprite3D
{
    DL_NODE(PacingSprite, AnimatedSprite3D)

public:
    /// Where it walks to, in metres from where it starts.
    Vector3 path{4, 0, 0};
    /// How many frames one way takes (60 frames: a second).
    int walkFrames = 240;

    void ready() override
    {
        const Vector3 home = position;
        Tween &walk = createTween().setLoops();
        walk.tweenCallback<&PacingSprite::faceOut>(this);
        walk.tweenProperty(*this, "position", home + path, walkFrames);
        walk.tweenCallback<&PacingSprite::faceBack>(this);
        walk.tweenProperty(*this, "position", home, walkFrames);
    }

    /// Turns its +x (the art's right) along `path`.
    void faceOut() { rotation.y = atan2Fx(-path.z, path.x) & 0x7FFF; }
    /// Turns its +x back towards where it started.
    void faceBack() { rotation.y = atan2Fx(path.z, -path.x) & 0x7FFF; }
};

// The title (scenes/title.scene.json, the top screen): a neon floor in perspective racing
// towards the horizon (PerspectiveEffect, repeating forever), under a sky on the front layer;
// the title's text waves line by line (a WaveEffect under the name: the text layer); everything trails
// (ScreenEnvironment's echo: display capture).

#pragma once

#include "look.h"

#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/compositor/perspective_effect.h"
#include "duality/nodes/object/node_ref.h"

/// The title screen: flies the camera over the floor.
class Title : public Node2D
{
    DL_NODE(Title, Node2D)

public:
    /// The floor's camera.
    NodeRef<PerspectiveEffect> camera;

    void ready() override { setLook(rgb15(2, 1, 6)); }

    void process() override
    {
        t_ = (t_ + 90) & 0x7FFF;
        camera->rotation = (sinFx(t_) * 2600).toInt() & 0x7FFF; // sway left and right
        const fx12 s = sinFx(camera->rotation), c = cosFx(camera->rotation);
        camera->position += Vector2{s, -c} * 3; // forward, the way it looks
        if (camera->position.y < -51200) // far enough: the floor repeats every 512, so jump back by 100 of those
            camera->position.y += 51200;
    }

private:
    int t_ = 0;
};

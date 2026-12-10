// Particles that fire again as soon as their last particle dies (scenes/sparks.scene.json): a one-shot
// whose `finished` turns `emitting` back on.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/tree/scene_tree.h"

/// A one-shot effect that starts again each time it finishes. Start goes to the cube scene.
class RepeatingParticles : public Particles3D
{
    DL_NODE(RepeatingParticles, Particles3D)

public:
    void ready() override { finished.connect<&RepeatingParticles::onFinished>(this); }

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene("cube");
    }

    /// Fires the effect again (connected to `finished`).
    void onFinished(Particles3D &) { emitting = true; }
};

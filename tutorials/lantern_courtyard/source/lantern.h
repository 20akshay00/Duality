#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// A lantern waiting in the courtyard: picked up when the lamplighter walks into it.
class Lantern : public Area3D
{
    DL_NODE(Lantern, Area3D)

public:
    /// The lantern's model, shrunk away when it is picked up.
    NodeRef<Node3D> model;
    /// The sparks thrown up when it is picked up.
    NodeRef<Particles3D> sparks;
    /// Emitted once, when the lamplighter picks it up.
    Signal<Lantern &> collected;

    void ready() override
    {
        bodyEntered.connect<&Lantern::onBodyEntered>(this);
    }

private:
    void onBodyEntered(PhysicsBody3D &)
    {
        if (taken_)
            return;
        taken_ = true;
        audio::play("pickup");
        if (sparks)
        {
            sparks->emitting = true;
            sparks->restart();
        }
        if (model)
            createTween().tweenProperty(*model, "scale", Vector3{0, 0, 0}, 12).setTrans(Trans::Back).setEase(Ease::In);
        collected.emit(*this);
    }

    bool taken_ = false;
};

// A thicket of brambles (scenes/play.scene.json): it blocks the way (its StaticBody3D) until the wizard's
// fire has played on it for `burnFrames` frames, then it flares up (its one-shot fire and the "burn"
// sound), its picture goes
// and its body is freed. The wizard finds brambles through the "burnable" group (source/wizard_player.h).

#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/static_body3d.h"

/// Brambles that block a way until burned: fire on them for `burnFrames` frames burns them away.
class Bramble : public Node3D
{
    DL_NODE(Bramble, Node3D)

public:
    /// How many frames of fire it takes to burn (60 frames: a second).
    /// @range 1 600 1
    int burnFrames = 45;
    /// The picture, hidden once burned.
    NodeRef<Node3D> look;
    /// The body that blocks the way, freed once burned.
    NodeRef<StaticBody3D> body;
    /// A one-shot fire that flares up as it burns.
    NodeRef<Particles3D> flare;

    /// Whether it has burned away.
    bool burned() const { return heat >= burnFrames; }

    /// One frame of fire on it.
    void scorch()
    {
        if (burned() || ++heat < burnFrames)
            return;
        if (look)
            look->visible = false;
        if (body)
            body->queueFree();
        audio::play("burn");
        if (flare)
        {
            flare->emitting = true;
            flare->restart();
        }
    }

private:
    int heat = 0;
};

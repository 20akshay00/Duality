// A thicket of brambles (scenes/play.scene.json): it blocks the way (its StaticBody3D) until the wizard's
// fire has played on it for `burnFrames` frames, then it flares up (its one-shot fire and the "burn"
// sound), its picture goes
// and its body is freed. The wizard finds brambles through Bramble::all() (source/wizard_player.h).

#pragma once

#include "duality/audio/audio.h"
#include "duality/core/assert.h"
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

    /// The brambles in the tree, `count` of them.
    static Bramble *const *all(int &count)
    {
        count = count_;
        return list_;
    }

    void onEnterTree() override
    {
        if (count_ == MAX)
            DL_PANIC("Bramble: more than %d in the tree", MAX);
        list_[count_++] = this;
    }

    void onExitTree() override
    {
        for (int i = 0; i < count_; i++)
            if (list_[i] == this)
                list_[i] = list_[--count_];
    }

private:
    static constexpr int MAX = 16;
    inline static Bramble *list_[MAX] = {};
    inline static int count_ = 0;
    int heat = 0;
};

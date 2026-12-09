// The clock tower's drive (scenes/tower_world.scene.json): one looping tween counts frames, and every
// GearTurn below this node is set from the count, each at its own speed. One tween for all the wheels
// keeps the tween pool free (32 tweens) and the meshing gears exactly in step.

#pragma once

#include "duality/core/assert.h"
#include "duality/nodes/tree/tween.h"
#include "gear_turn.h"

/// Turns every `GearTurn` below it, each at its own speed, from one clock.
class Clockwork : public Node3D
{
    DL_NODE(Clockwork, Node3D)

public:
    /// How many frames before the motion repeats: a whole number of turns of every wheel below
    /// (43200, 12 minutes, suits wheels of 480, 960, 3600 and 43200 frames a turn).
    int loopFrames = 43200;

    void ready() override
    {
        collect(*this);
        createTween().setLoops().tweenMethod<&Clockwork::showFrame>(this, 0, loopFrames, loopFrames);
    }

    /// Sets every wheel for `frame` frames after the start.
    void showFrame(int frame)
    {
        for (int i = 0; i < wheelCount; i++)
            wheels[i]->showFrame(frame);
    }

private:
    static constexpr int MAX_WHEELS = 48;
    GearTurn *wheels[MAX_WHEELS] = {};
    int wheelCount = 0;

    void collect(Node &node)
    {
        for (Node &child : node.children())
        {
            if (auto *wheel = child.as<GearTurn>())
            {
                if (wheelCount == MAX_WHEELS)
                    DL_PANIC("Clockwork: more than %d GearTurns below it", MAX_WHEELS);
                wheels[wheelCount++] = wheel;
            }
            collect(child);
        }
    }
};

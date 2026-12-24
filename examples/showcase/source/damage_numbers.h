// DamageNumbers (scenes/clash.scene.json): numbers that rise off a hero running across a scrolling map
// (docs/engine-pieces-plan.md, E8b). Its children are the numbers, used in turn: a WorldLabel2D is drawn once
// when its number is set, then only moves.

#pragma once

#include "duality/core/random.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/nodes/tree/tween.h"

/// Shows a damage number over `target` every few frames, on each Label child in turn.
class DamageNumbers : public Node2D
{
    DL_NODE(DamageNumbers, Node2D)

public:
    /// What is hit: the numbers start around it.
    NodeRef<Node2D> target;
    /// Frames between two numbers.
    /// @range 1 60
    int interval = 3;
    /// How long a number rises, in frames.
    /// @range 1 120
    int riseFrames = 48;

    void process() override
    {
        if (++wait_ < interval)
            return;
        wait_ = 0;
        Label *number = nextNumber();
        if (!number)
            return;
        Random &random = Random::game();
        number->format("%d", random.range(1, 1000));
        number->position = target->position + Vector2{random.range(-40, 41), random.range(-20, 1)};
        tree()->createTween()
            .tweenProperty(*number, "position", number->position + Vector2{0, -32}, riseFrames)
            .setTrans(Trans::Cubic)
            .setEase(Ease::Out);
    }

private:
    int wait_ = 0, next_ = 0;

    // The child after the last one used, round and round; nullptr without a Label child.
    Label *nextNumber()
    {
        int i = 0;
        Label *first = nullptr;
        for (Node &child : children())
            if (Label *label = child.as<Label>())
            {
                first = first ? first : label;
                if (i++ == next_)
                {
                    next_++;
                    return label;
                }
            }
        next_ = 1;
        return first;
    }
};

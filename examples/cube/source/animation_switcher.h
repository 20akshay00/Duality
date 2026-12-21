// Crossfades a model between walking and standing (scenes/animation.scene.json, 3D-14): A switches
// the player's animation, blending over blendTime seconds; the label says which one plays.

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/3d/skeleton/animation_player.h"

#include <cstring>

/// Switches an AnimationPlayer between "Walk" and "Idle" when A is pressed, blending one into the
/// other.
class AnimationSwitcher : public Node
{
    DL_NODE(AnimationSwitcher, Node)

public:
    /// The player it switches.
    NodeRef<AnimationPlayer> player;
    /// The label that says which animation plays (none: nothing says it).
    NodeRef<Label> label;
    /// How long each switch blends, in seconds.
    /// @range 0 2 0.05
    fx12 blendTime = 0.4;

    void ready() override { player->animationStarted.connect<&AnimationSwitcher::onStarted>(this); }

    void process() override
    {
        if (input::pressed("switch_animation"))
            player->play(std::strcmp(player->currentAnimation(), "Walk") == 0 ? "Idle" : "Walk", blendTime);
    }

    /// Shows the animation that just started on the label.
    void onStarted(AnimationPlayer &p)
    {
        if (label)
            label->setText(std::strcmp(p.currentAnimation(), "Walk") == 0 ? "A: stand (walking)" : "A: walk (standing)");
    }
};

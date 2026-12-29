// The walking scene's player (scenes/walk.scene.json, 3D-19): a capsule that walks over the level's
// collision mesh with moveAndSlide. Left / Right turn it, Up / Down walk forwards and back, A jumps.
// The camera is its child, so it follows behind. The walker model under it walks while it moves.

#pragma once

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstring>

/// A character walked with the D-pad: Left / Right turn, Up / Down walk, A jumps. It falls, lands, slides
/// along walls and climbs slopes up to 45 degrees.
class WalkingPlayer : public CharacterBody3D
{
    DL_NODE(WalkingPlayer, CharacterBody3D)

public:
    /// The walking speed, in metres per frame (0.05 is 3 m/s).
    /// @range 0 0.5 0.005
    fx12 walkSpeed = 0.05;
    /// How far it turns each frame Left or Right is held, in binary radians (32768 = one turn; 400 is
    /// 4.4 degrees).
    int turnSpeed = 400;
    /// How fast it starts upwards when jumping, in metres per frame.
    /// @range 0 0.5 0.005
    fx12 jumpSpeed = 0.09;
    /// What each frame takes off the upward speed, in metres per frame per frame.
    /// @range 0 0.05 0.0005
    fx12 gravity = 0.006;
    /// The model's AnimationPlayer: "Walk" while moving, "Idle" standing (none: no animation).
    NodeRef<AnimationPlayer> player;
    /// The scene Start goes to.
    const char *nextScene = "raw";

    void process() override
    {
        if (input::pressed("next_scene"))
            tree()->changeScene(nextScene);
        const int turn = (input::held("turn_left") ? turnSpeed : 0) - (input::held("turn_right") ? turnSpeed : 0);
        rotation.y = (rotation.y + turn) & 0x7FFF;
        const fx12 step = (input::held("turn_up") ? walkSpeed : fx12(0)) - (input::held("turn_down") ? walkSpeed : fx12(0));
        // Forwards is -z turned by the yaw: (-sin, 0, -cos).
        velocity.x = -sinFx(rotation.y) * step;
        velocity.z = -cosFx(rotation.y) * step;
        if (isOnFloor())
            velocity.y = input::pressed("jump") ? jumpSpeed : -gravity;
        else
            velocity.y -= gravity;
        moveAndSlide();
        if (position.y < -10) // fell out of the level: back to the start
            position = {0, 1, 0};
        if (player)
        {
            const char *wanted = step != 0 && isOnFloor() ? "Walk" : "Idle";
            if (const char *now = player->currentAnimation(); !now || std::strcmp(now, wanted) != 0)
                player->play(wanted, 0.2);
        }
    }
};

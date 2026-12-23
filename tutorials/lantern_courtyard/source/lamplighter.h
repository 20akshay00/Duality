#pragma once

#include "duality/audio/audio.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/object/node_ref.h"

#include <cstring>

/// The player: walks with the D-pad, relative to the way the camera faces, and raises its lantern to
/// flare.
class Lamplighter : public CharacterBody3D
{
    DL_NODE(Lamplighter, CharacterBody3D)

public:
    /// The walking speed, in metres per frame (0.03 is 1.8 m/s).
    /// @range 0 0.2 0.005
    fx12 walkSpeed = 0.03;
    /// What each frame adds to the falling speed, in metres per frame per frame.
    /// @range 0 0.05 0.001
    fx12 gravity = 0.01;
    /// The most it turns towards the way it walks each frame, in binary radians (32768 = one turn; 1600
    /// is 18 degrees).
    int turnRate = 1600;
    /// The node whose turn about y says which way "forwards" is: the camera's rig.
    NodeRef<Node3D> camera;
    /// The model's AnimationPlayer: "Walk" while moving, "Idle" standing, "Flare" once on a flare.
    NodeRef<AnimationPlayer> player;
    /// The burst of sparks from the lantern on a flare.
    NodeRef<Particles3D> sparks;

    void process() override
    {
        walk();
        animate();
    }

    /// Raises the lantern: plays "Flare", throws the sparks and plays the sound.
    void flare()
    {
        flaring_ = true;
        if (player)
            player->play("Flare", 0.05);
        if (sparks)
        {
            sparks->emitting = true;
            sparks->restart();
        }
        audio::play("flare");
    }

private:
    void walk()
    {
        // The D-pad in the camera's frame: forwards is -z, right is +x.
        const fx12 right = fx12(input::held("move_right") ? 1 : 0) - fx12(input::held("move_left") ? 1 : 0);
        const fx12 back = fx12(input::held("move_back") ? 1 : 0) - fx12(input::held("move_forward") ? 1 : 0);
        // Turned by the camera's yaw: a turn about y takes (x, z) to (x cos + z sin, -x sin + z cos).
        const int yaw = camera ? camera->rotation.y : 0;
        const fx12 c = cosFx(yaw), s = sinFx(yaw);
        fx12 dx = right * c + back * s;
        fx12 dz = back * c - right * s;
        moving_ = dx != 0 || dz != 0;
        if (moving_)
        {
            // Face the way it walks, turning a little each frame (forwards is -z, hence the minus signs).
            const int wanted = atan2Fx(-dx, -dz);
            int turn = ((wanted - rotation.y + 16384) & 0x7FFF) - 16384; // the short way round
            turn = turn > turnRate ? turnRate : turn < -turnRate ? -turnRate : turn;
            rotation.y = (rotation.y + turn) & 0x7FFF;
        }
        if (right != 0 && back != 0) // diagonals no faster: times 1 / sqrt 2
        {
            dx = dx * fx12::fromRaw(2896);
            dz = dz * fx12::fromRaw(2896);
        }
        velocity.x = dx * walkSpeed;
        velocity.z = dz * walkSpeed;
        velocity.y = isOnFloor() ? -gravity : velocity.y - gravity;
        moveAndSlide();
    }

    void animate()
    {
        if (!player)
            return;
        if (flaring_ && std::strcmp(player->currentAnimation(), "Flare") == 0 && player->isPlaying())
            return; // the flare plays to its end
        flaring_ = false;
        const char *wanted = moving_ ? "Walk" : "Idle";
        if (std::strcmp(player->currentAnimation(), wanted) != 0)
            player->play(wanted, 0.15);
    }

    bool moving_ = false;
    bool flaring_ = false;
};

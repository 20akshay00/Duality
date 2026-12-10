// The wizard (scenes/play.scene.json): walks with the D-pad relative to the camera (source/camera_rig.h),
// turning to face the way it goes; B jumps; A held casts fire forwards (its Particles3D child), which
// burns brambles in front of it (source/bramble.h). Movement is the walking demo's (examples/cube,
// walking_player.h): moveAndSlide over the ruin's collision mesh.

#pragma once

#include "bramble.h"

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/animation_player.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/character_body3d.h"

#include <cstring>

/// The player: the D-pad walks relative to the camera, B jumps, A held casts fire forwards.
class WizardPlayer : public CharacterBody3D
{
    DL_NODE(WizardPlayer, CharacterBody3D)

public:
    /// The walking speed, in metres per frame (0.05 is 3 m/s).
    /// @range 0 0.5 0.005
    fx12 walkSpeed = 0.05;
    /// How fast it starts upwards when jumping, in metres per frame.
    /// @range 0 0.5 0.005
    fx12 jumpSpeed = 0.09;
    /// What each frame takes off the upward speed, in metres per frame per frame.
    /// @range 0 0.05 0.0005
    fx12 gravity = 0.006;
    /// How much of the way to the wanted speed it gets each frame: lower is more gradual starts and stops.
    /// @range 0.05 1 0.05
    fx12 grip = 0.25;
    /// The most it turns towards the way it walks each frame, in binary radians (32768 = one turn; 1600 is
    /// 18 degrees): it swings round over a few frames instead of snapping.
    int turnRate = 1600;
    /// How far the fire reaches, in metres.
    /// @range 0 8 0.1
    fx12 fireReach = 2.5;
    /// The camera rig: the D-pad's directions turn with it.
    NodeRef<Node3D> cameraRig;
    /// The fire, sprayed along this node's forward (-z) while A is held.
    NodeRef<Particles3D> fire;
    /// The model's AnimationPlayer: "Jump" in the air; "CastStart" once when A is pressed (the staff swung
    /// up and thrust out), then "Cast" while it is held; "Walk" moving, else "Idle" (none: no animation).
    NodeRef<AnimationPlayer> player;

    void ready() override { start = position; }

    void process() override
    {
        walk();
        cast();
        if (position.y < -10) // fell off the hilltop: back to the start
        {
            position = start;
            velocity = {};
        }
    }

private:
    Vector3 start;
    bool winding = false; // A pressed, the wind-up not yet over

    void walk()
    {
        // The D-pad in the camera's frame: forwards is -z, right is +x.
        const fx12 right = (input::held("move_right") ? fx12(1) : fx12(0)) - (input::held("move_left") ? fx12(1) : fx12(0));
        const fx12 back = (input::held("move_back") ? fx12(1) : fx12(0)) - (input::held("move_forward") ? fx12(1) : fx12(0));
        fx12 speed = walkSpeed;
        if (right != 0 && back != 0)
            speed = speed * fx12::fromRaw(2896); // 1 / sqrt 2: diagonals no faster
        // Turned by the rig's yaw (a turn about y takes (x, z) to (x cos + z sin, -x sin + z cos)).
        const int yaw = cameraRig ? cameraRig->rotation.y : 0;
        const fx12 c = cosFx(yaw), s = sinFx(yaw);
        const fx12 dx = (right * c + back * s) * speed;
        const fx12 dz = (back * c - right * s) * speed;
        // Ease towards the wanted speed (less grip in the air), so starts and stops aren't instant.
        const fx12 g = isOnFloor() ? grip : grip / 2;
        velocity.x += (dx - velocity.x) * g;
        velocity.z += (dz - velocity.z) * g;
        const bool moving = dx != 0 || dz != 0;
        if (moving) // turn towards the way it goes (forwards is (-sin, -cos) of the yaw), the short way round
        {
            const int wanted = atan2Fx(-dx, -dz);
            int turn = ((wanted - rotation.y + 16384) & 0x7FFF) - 16384;
            turn = turn > turnRate ? turnRate : turn < -turnRate ? -turnRate : turn;
            rotation.y = (rotation.y + turn) & 0x7FFF;
        }
        if (isOnFloor())
            velocity.y = input::pressed("jump") ? jumpSpeed : -gravity;
        else
            velocity.y -= gravity;
        moveAndSlide();
        if (player)
        {
            const char *wanted = !isOnFloor() ? "Jump" : moving ? "Walk" : "Idle";
            if (input::held("cast"))
                wanted = thrusting() ? "CastStart" : "Cast";
            if (const char *now = player->currentAnimation(); !now || std::strcmp(now, wanted) != 0)
                player->play(wanted, 0.2);
        }
    }

    /// Whether the cast's wind-up is still playing: from pressing A until "CastStart" ends.
    bool thrusting() const
    {
        return winding && player && std::strcmp(player->currentAnimation(), "CastStart") == 0 && player->isPlaying();
    }

    void cast()
    {
        if (input::pressed("cast"))
            winding = true;
        const bool casting = input::held("cast") && !thrusting(); // the fire comes with the thrust
        if (!input::held("cast"))
            winding = false;
        if (fire)
            fire->emitting = casting;
        if (!casting)
            return;
        // Brambles within reach, in front (within about 45 degrees of forwards), on the ground plane.
        const fx12 fx = -sinFx(rotation.y), fz = -cosFx(rotation.y);
        int count = 0;
        Bramble *const *brambles = Bramble::all(count);
        for (int i = 0; i < count; i++)
        {
            Vector3 to = brambles[i]->globalPosition() - globalPosition();
            to.y = 0;
            const fx12 distance = to.length();
            if (distance > fireReach)
                continue;
            if (distance < fx12::fromRaw(2048) || to.x * fx + to.z * fz > distance * fx12::fromRaw(2896))
                brambles[i]->scorch();
        }
    }
};

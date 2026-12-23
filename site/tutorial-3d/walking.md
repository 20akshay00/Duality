# A lamplighter that walks

In Falling Catch, Left always moved the basket left. In a 3D game the camera can turn, and a player
expects Up to walk away from the camera whichever way it faces. So the lamplighter's script reads
the D-pad and turns it by the camera's heading before moving.

## The actions

Open Project > Project settings, go to the Input map tab, and add these actions:

| Action | Button |
|---|---|
| `move_forward`, `move_back`, `move_left`, `move_right` | Up, Down, Left, Right |
| `camera_left`, `camera_right` | L, R |

## A body that walks

The lamplighter collides with the courtyard's floor and walls, which is what a
{doc}`CharacterBody3D <../reference/characterbody3d>` does. Its script sets `velocity` each frame and
calls `moveAndSlide()`, which moves it and slides it along whatever it hits. The courtyard's model
brought its walls and floor with it as a collision mesh (a part whose name ends in `-colonly` is
collision only, never drawn), so there is nothing else to add for the level.

Add a CharacterBody3D under `Courtyard`, name it `Lamplighter`, and put it at (0, 0.5, 2.8), in the
open front of the courtyard. Its shape starts as a capsule. Give it a `radius` of 0.2 and a `height` of
0.8, the lamplighter's size. Set its `layer` to 2. Layer 1 is the level's, and the lamplighter on a
layer of its own lets the lanterns notice it alone, in the next chapter. Its `mask` stays 1, so it
collides with the level.

Attach a script and keep the class name `Lamplighter`:

```cpp
#pragma once

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/3d/physics/character_body3d.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/object/node_ref.h"

#include <cstring>

/// The player: walks with the D-pad, relative to the way the camera faces.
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
    /// The model's AnimationPlayer: "Walk" while moving, "Idle" standing.
    NodeRef<AnimationPlayer> player;

    void process() override
    {
        walk();
        animate();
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
        const char *wanted = moving_ ? "Walk" : "Idle";
        if (std::strcmp(player->currentAnimation(), wanted) != 0)
            player->play(wanted, 0.15);
    }

    bool moving_ = false;
};
```

Two things in it differ from Godot. The numbers are `fx12`, fixed point with 12 bits after the point,
because the DS has no floating-point unit (the course's [first chapter](../onboarding/machine.md)
explains why). And an angle is an `int` in binary radians, where 32768 is one whole turn, so turning
wraps with `& 0x7FFF` and `cosFx` and `sinFx` look the angle up in a table. A speed is in metres per
frame: the game runs at 60 frames a second, so 0.03 is 1.8 metres a second.

On the floor, `velocity.y` stays a small step downwards, which keeps the body pressed to the ground on
the way down a slope. In the air, each frame adds `gravity` to the fall.

## The model and its animations

Drag `lamplighter.glb` onto `Lamplighter` and rename the instance `Model`. Set its `position` to
(0, -0.4, 0), so its feet are at the bottom of the capsule, and its `rotation` to (0, 180, 0). The
model faces +z, towards a camera behind it, and the game's forward is -z.

The instance has a `Skeleton3D` with the lamplighter's twelve bones and an
{doc}`AnimationPlayer <../reference/animationplayer>` with its three animations: `Idle`, `Walk` and
`Flare`. Point the script's `player` at `Model/AnimationPlayer`. `play("Walk", 0.15)` crossfades to
the walk over 0.15 seconds, so the lamplighter doesn't snap from standing to walking.

The lantern on the pole should glow. Add a {doc}`BoneAttachment3D <../reference/boneattachment3d>`
under `Model/Skeleton3D`, call it `Lamp`, and set its `boneName` to Lamp. It follows that bone as the
animations swing it. Under it, add a Particles3D called `Glow` at (0, 0.13, 0), where the lantern
hangs, with the `effect` `lantern_glow`.

## A shadow

The lamplighter isn't in the bake, so it casts no shadow on the courtyard yet. The DS draws shadows
as volumes: a {doc}`ShadowVolume3D <../reference/shadowvolume3d>` darkens the solid surfaces inside
it. Add one under `Lamplighter` at (0, -0.85, 0) with the `scale` (0.36, 0.75, 0.36), a cylinder
reaching from the lamplighter's middle to below its feet.

That cylinder also passes through the lamplighter, which would darken it too. The DS skips surfaces
whose *polygon ID* matches the shadow's, and the shadow takes its ID from its parent's material. So
`materials/lamplighter/Lamplighter.material.json` gives the model the ID 1:

```json
{ "albedoTexture": "lamplighter/lamplighter", "polygonId": 1 }
```

## The camera that follows

A camera in a 3D game follows the player and must not end up inside a wall. The first is a script,
the second a {doc}`SpringArm3D <../reference/springarm3d>`: it casts its length out behind it, and
pulls its children in front of whatever it hits.

Delete the Camera3D from the last chapter. Add a Node3D called `CameraRig`, attach a script with the
class name `CameraRig`, and fill it in:

```cpp
#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/nodes/object/node_ref.h"

/// Follows `target` a little behind it each frame and turns about it while L or R is held, carrying
/// the camera on a SpringArm3D child.
class CameraRig : public Node3D
{
    DL_NODE(CameraRig, Node3D)

public:
    /// What it follows.
    NodeRef<Node3D> target;
    /// How much of the way to the target it closes each frame (1: at once).
    /// @range 0.02 1 0.02
    fx12 follow = 0.15;
    /// How fast it turns while L or R is held, in binary radians a frame (32768 = one turn; 220 is 2.4
    /// degrees).
    int turnSpeed = 220;

    void ready() override
    {
        if (target)
            position = target->position;
    }

    void process() override
    {
        if (input::held("camera_left"))
            rotation.y = (rotation.y + turnSpeed) & 0x7FFF;
        if (input::held("camera_right"))
            rotation.y = (rotation.y - turnSpeed) & 0x7FFF;
        if (target)
            position += (target->position - position) * follow;
    }
};
```

Set its `target` to `Lamplighter`, and the lamplighter's `camera` to `CameraRig`. Under the rig, add a
SpringArm3D called `Arm`, with these properties:

| Property | Value | What it does |
|---|---|---|
| `position` | (0, 0.3, 0) | the pivot, a little above the lamplighter's middle |
| `rotation` | (-24, 0, 0) | tilts the arm, so the camera looks down on the courtyard |
| `springLength` | 4 | the camera's distance when nothing is in the way, in metres |
| `margin` | 0.3 | how far in front of a wall the camera stops |
| `exclude` | `Lamplighter` | the arm passes through the lamplighter's own capsule |
| `extendEase` | 0.1 | it pulls in at once and moves back out slowly |

Under `Arm`, add a Camera3D with `current` on and the `zFar` 30, and leave its position at zero. The
arm reaches along its own +z, behind it, and puts its children at its end each frame, so the camera
sits 4 metres back, looking along the arm's -z at the pivot.

Press F5. The D-pad walks the lamplighter round the courtyard, Up is always away from the camera,
and L and R swing the camera round. Walk up to a wall with the camera behind you, and the camera
moves in front of the wall instead of into it.

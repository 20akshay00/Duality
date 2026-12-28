# A lamplighter that walks

In Falling Catch, Left always moved the mouse left. In a 3D game the camera can turn, and a player
expects Up to walk away from the camera whichever way it faces. So the lamplighter's script has to
turn the D-pad's direction by the camera's before it moves.

## The actions

The lamplighter walks with the D-pad, and L and R turn the camera. Open Project > Project settings, go to the
Input map tab, and add these actions:

| Action | Button |
|---|---|
| `move_forward`, `move_back`, `move_left`, `move_right` | Up, Down, Left, Right |
| `camera_left`, `camera_right` | L, R |

## A body that walks

The lamplighter has to stand on the floor and stop at the walls. A
{doc}`CharacterBody3D <../reference/characterbody3d>` is the node for that. Its script says how fast it wants to
move, and the node moves it and slides it along whatever it hits.

1. Add a CharacterBody3D under `Courtyard`, name it `Lamplighter`, and put it at (0, 0.5, 2.8), in the open front
   of the courtyard.
2. Its shape starts as a capsule, a cylinder with round ends. Give it a `radius` of 0.2 and a `height` of 0.8, the
   lamplighter's size.
3. Set its `layer` to 2. Layer 1 is the level's. With the lamplighter alone on layer 2, the lanterns can look for it
   and nothing else, in the next chapter.
4. Leave its `mask` at 1, so it collides with the level.

The level needs nothing more. Its model came with a second, simpler mesh of the walls and floor, which is only for
collisions and is never drawn.

Attach a script to `Lamplighter`, keep the class name, and fill it in:

```{code-block} cpp
:caption: source/lamplighter.h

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

That's a lot of code at once, so let's take `walk()` from the top:

- `right` and `back` are what the D-pad asks for, each -1, 0 or 1. Holding Left and Right together gives 0.
- `dx` and `dz` are the same direction turned by the camera's heading, `yaw`. If the camera has turned a quarter of
  the way round, so has the meaning of Up.
- The lamplighter turns to face the way it walks, by at most `turnRate` a frame, so it doesn't spin round at once.
- Holding two directions would make it walk about 1.4 times as fast, so diagonals are scaled down.
- On the floor, `velocity.y` is a small step downwards, which keeps the lamplighter on the ground when it walks
  down a slope. In the air, `gravity` adds to the fall each frame.
- `moveAndSlide()` moves the body by `velocity`, in metres per frame. At 60 frames a second, 0.03 is 1.8 metres a
  second.

An angle in duality's code is a whole number, and 32768 is one full turn. The DS is quick with whole numbers, and an
angle past a full turn wraps round with `& 0x7FFF`. In the Inspector you still type degrees.

## The model and its animations

So far the lamplighter is an invisible capsule. Give it its model:

1. Drag `lamplighter.glb` onto `Lamplighter` and rename the instance `Model`.
2. Set its `position` to (0, -0.4, 0), so its feet are at the bottom of the capsule.
3. Set its `rotation` to (0, 180, 0). The model was made facing +z, and in the game forwards is -z.
4. Select `Lamplighter` and set its `player` to `Model/AnimationPlayer`.

The model came with a skeleton of twelve bones, which is the `Skeleton3D` inside the instance, and an
{doc}`AnimationPlayer <../reference/animationplayer>` with three animations, `Idle`, `Walk` and `Flare`. The
script's `animate()` picks one. In `play("Walk", 0.15)`, the second number blends into the walk over 0.15 seconds,
so the lamplighter doesn't snap from standing to walking.

The lantern on its pole should glow, wherever the animation swings it:

1. Under `Model/Skeleton3D`, add a {doc}`BoneAttachment3D <../reference/boneattachment3d>` called `Lamp`, and set its
   `boneName` to `Lamp`. It follows that bone, and whatever is inside it follows too.
2. Under `Lamp`, add a Particles3D called `Glow` at (0, 0.13, 0), where the lantern hangs, with the `effect`
   `lantern_glow`.

## A shadow

The lamplighter isn't in the bake, so it casts no shadow and seems to float. On the DS, a shadow is an invisible
shape that darkens the surfaces inside it. Add a {doc}`ShadowVolume3D <../reference/shadowvolume3d>` called `Shadow`
under `Lamplighter`, at (0, -0.85, 0) with the `scale` (0.36, 0.75, 0.36). It's a cylinder that reaches from the
lamplighter's middle to below its feet, so it leaves a round shadow on the ground.

The lamplighter's legs are inside that cylinder too, and they shouldn't go dark. Every polygon on the DS can carry a
number, its polygon ID, and a shadow skips the ones that have its own number. The shadow takes its number
from the lamplighter's material, which the starter already sets to 1:

```{code-block} json
:caption: materials/lamplighter/Lamplighter.material.json

{ "albedoTexture": "lamplighter/lamplighter", "polygonId": 1 }
```

## The camera that follows

The camera has to follow the lamplighter, and it must not end up inside a wall. We'll build it from three nodes, one
inside the other. A rig follows the lamplighter and turns, an arm holds the camera at a distance and
shortens when a wall is in the way, and the camera sits at the arm's end.

Delete the Camera3D from the last chapter. Add a Node3D under `Courtyard` called `CameraRig`, attach a script to it
with the class name `CameraRig`, and fill it in:

```{code-block} cpp
:caption: source/camera_rig.h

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

Each frame the rig covers 15% of the distance to the lamplighter, so it lags a little when the lamplighter sets
off and settles gently when it stops.

1. Set the rig's `target` to `Lamplighter`, and the lamplighter's `camera` to `CameraRig`.
2. Under the rig, add a {doc}`SpringArm3D <../reference/springarm3d>` called `Arm`, with the properties below.
3. Under `Arm`, add a Camera3D called `Camera`, with `fov` 55, `zNear` 0.25, `zFar` 30 and `current` on, as before.
   Leave its position at zero, because the arm places it.

| Property | Value | What it does |
|---|---|---|
| `position` | (0, 0.3, 0) | the pivot, a little above the lamplighter's middle |
| `rotation` | (-24, 0, 0) | tilts the arm, so the camera looks down on the courtyard |
| `springLength` | 4 | the camera's distance when nothing is in the way, in metres |
| `margin` | 0.3 | how far in front of a wall the camera stops |
| `exclude` | `Lamplighter` | the arm passes through the lamplighter's own capsule |
| `extendEase` | 0.1 | it pulls in at once and moves back out slowly |

The arm reaches backwards, along its own +z, and puts whatever is inside it at its end. So the camera sits 4 metres
behind the lamplighter and looks along the arm at it.

Press F5. The D-pad walks the lamplighter round the courtyard, Up is always away from the camera,
and L and R swing the camera round. Walk up to a wall with the camera behind you, and the camera
moves in front of the wall instead of into it.

![The lamplighter beside the well, with the camera turned to the side](images/walking.png){.ds-screens}

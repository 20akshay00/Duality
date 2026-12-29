# An actor who runs and jumps

A character in a platformer falls, lands, and stops at walls. duality does the difficult half of that, finding out what
the knight runs into. Our script only has to say where the knight wants to go.

## The knight's nodes

First the input actions, under Project > Project settings on the Input map tab. Give each one two or more buttons, so
that either hand can play while the other holds the stylus:

| Action | Buttons |
|---|---|
| `left` | Left, Y |
| `right` | Right, A |
| `jump` | Up, B, L, R |

Then the knight:

1. Add a {doc}`CharacterBody2D <../reference/characterbody2d>` under `Theatre` and call it `Actor`. It's a
   node that a script moves and that solid things stop.
2. Set its `shape` to Rect, its `halfSize` to (6, 12), and its `position` to (40, 148).
3. Drag `actor.png` onto it. Set the new sprite's `position` to (0, -2) and its `zIndex` to 2, which puts the knight in front of
   everything.

The shape is 12 by 24 pixels, smaller than the picture. The sword and the cape stick out of it, so they don't catch on
walls. The knight's feet are 12 pixels below the middle, and at y 148 they're on the boards, whose top is at y 160.

## Running and jumping

Attach a script to `Actor`, keep the class name `Actor`, and fill it in:

```{code-block} cpp
:caption: source/actor.h

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/character_body2d.h"
#include "duality/nodes/object/node_ref.h"

/// The actor, who runs and jumps across the stage.
class Actor : public CharacterBody2D
{
    DL_NODE(Actor, CharacterBody2D)

public:
    /// Running speed, in pixels per frame.
    fx12 speed = 1.5;
    /// How much faster it falls each frame.
    fx12 gravity = 0.25;
    /// The upward speed a jump starts with, in pixels per frame.
    fx12 jumpSpeed = 5;
    /// Its picture.
    NodeRef<Sprite2D> sprite;

    void ready() override { start_ = position; }

    void process() override
    {
        velocity.x = input::axis("left", "right") * speed;
        velocity.y = isOnFloor() ? gravity : velocity.y + gravity;
        if (isOnFloor() && input::pressed("jump"))
            velocity.y = -jumpSpeed;
        moveAndSlide();

        // Its picture: 0 stands, 1 to 3 run, 4 is in the air.
        if (velocity.x != 0)
            sprite->scale.x = velocity.x < 0 ? -1 : 1; // drawn facing right, mirrored to face left
        steps_ = velocity.x != 0 ? steps_ + 1 : 0;
        constexpr int RUN[] = {1, 2, 3, 2};
        sprite->frame = !isOnFloor() ? 4 : velocity.x != 0 ? RUN[steps_ / 6 % 4] : 0;

        if (position.y > 220) // fell through the gap in the stage
        {
            position = start_;
            velocity = {0, 0};
        }
    }

private:
    Vector2 start_;
    int steps_ = 0;
};
```

Save the file, wait for "Game types updated" in the Output panel, and choose `Sprite` in the `sprite` list of
`Actor`.

Press F5. Run with the arrow keys and jump with Up. The knight lands on the hill, stops at its sides, and falls into the
trapdoor. The stage ends at the edge of the screen for now, so running off its right end is a fall too.

![The knight in mid-jump over the open trapdoor](images/actor.png){.ds-screens}

## How it moves

`velocity` is how far the knight wants to move in this frame. `moveAndSlide()` moves the body by that much, and
where something solid is in the way, it slides along it. Afterwards `isOnFloor()` says whether there's ground
below.

`input::axis("left", "right")` is -1, 0, or 1, for whichever button is held.

Gravity adds a little to the downward speed on every frame, so a fall gets faster. A jump works the same way in reverse.
It starts at 5 pixels a frame upwards, and gravity takes away a quarter of a pixel each frame until the knight stops
rising, 20 frames later and about 50 pixels up. That number decides what your levels can look like. The hill is 32
pixels high, so the knight can jump onto it, and a wall of 96 pixels would need some help.

On the floor, the script still pushes down a little, by `gravity`. That keeps the body touching the ground, so
`isOnFloor()` stays true.

## The picture

`actor.png` has five frames of 32 by 32 pixels, and `sprite->frame` picks one. `steps_` counts the frames of running,
and dividing it by 6 makes each picture last six frames, a tenth of a second. `% 4` starts again from the first after the fourth.

The knight is drawn facing right. A `scale` of -1 mirrors the picture, so the art doesn't need a second set.

## Falling

Nothing stops the knight in the trapdoor, so `position.y` keeps growing. At 220 the knight is out of sight below the
top screen, and the script puts it back at `start_`, the place it was in when the scene began. It sets `velocity` to zero as well, or the
knight would arrive at the start still falling at full speed.

One screen is a short play, so next the stage gets longer.

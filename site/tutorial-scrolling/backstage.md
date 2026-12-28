# Backstage

In a theatre, somebody out of sight turns a wheel and a cloud goes up. That somebody gets the bottom screen. We'll put a
rock and a gate in the knight's way, and give the player a wheel and a rope to deal with them.

## Things in the way

In Tiled, add to `stage.tmj`:

| What | Columns | Rows |
|---|---|---|
| the grey rock, with its pale edges | 22 to 27 | 4 to 9 |
| the castle's tower | 35 and 36 | 0 to 4 |
| the tower's lowest row, with the pale foot | 35 and 36 | 5 |

![The whole stage: hill, trapdoor, rock, tower](images/level.png)

The rock is 96 pixels high, and the knight jumps about 50. Under the tower there's an opening 64 pixels high,
which the gate will fill.

## Scenery that moves

The cloud and the gate have a lot in common. Each is solid, and each travels between two places when something
backstage moves it. One script does for both. Add a {doc}`StaticBody2D <../reference/staticbody2d>` under `Theatre`,
call it `Cloud`, and attach a script with the class name `Scenery`:

```{code-block} cpp
:caption: source/scenery.h

#pragma once

#include "duality/nodes/2d/physics/static_body2d.h"

/// A piece of scenery that something backstage moves: the cloud and the gate.
class Scenery : public StaticBody2D
{
    DL_NODE(Scenery, StaticBody2D)

public:
    /// How far it goes when it is moved all the way, in pixels.
    Vector2 travel;

    void ready() override { start_ = position; }

    /// Moves it to a part of its way: 0 is where it starts, 1 all the way (connected to a crank or a rope).
    void moveTo(fx12 part) { position = start_ + travel * part; }

private:
    Vector2 start_;
};
```

For the gate, add a second node under `Theatre`. This time pick `Scenery` from the list, and call it `Gate`. Then set both up:

| Property | `Cloud` | `Gate` |
|---|---|---|
| `shape` | Rect | Rect |
| `halfSize` | (26, 4) | (14, 32) |
| `position` | (322, 148) | (576, 128) |
| `oneWay` | ticked | not ticked |
| `travel` | (0, -84) | (0, -64) |

With `oneWay`, the cloud stops only what lands on it from above. The knight can walk past it and jump up through it.

Now their pictures:

1. Select `Cloud`, press Ctrl+Shift+A, and choose `cloud_picture`. Set its `position` to (0, 8).
2. Drag `gate.png` onto `Gate`, and set the new sprite's `zIndex` to -1. That's behind the stage, so the gate disappears behind the tower as it
   rises.

## The wheel

Add a Background2D under `Theatre` called `Backstage`. Set its `texture` to `backstage`, its `layer` to Back, its
`screens` to Bottom, its `position` to (0, 256), and its `zIndex` to -2.

Then add a Node2D called `Crank` at (80, 356). Drag `wheel.png` onto it, and set the new sprite's `screens` to Bottom. Attach
a script to `Crank`:

```{code-block} cpp
:caption: source/crank.h

#pragma once

#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

#include <algorithm>

/// A wheel on the bottom screen, turned with the stylus.
class Crank : public Node2D
{
    DL_NODE(Crank, Node2D)

public:
    /// How many turns take it from one end to the other.
    int turns = 2;
    /// Emitted as it turns, with how far it is: 0 to 1.
    Signal<fx12> moved;

    void process() override
    {
        const input::Touch &touch = input::touch();
        const fx12 x = touch.x - position.x, y = touch.y + 256 - position.y; // the bottom screen starts at y 256
        if (touch.pressed)
            held_ = x * x + y * y < 52 * 52;
        if (!touch.held)
            held_ = false;
        if (!held_)
            return;
        const int angle = atan2Fx(y, x); // a full turn is 32768
        if (!touch.pressed)
        {
            // The shorter way round from the last angle to this one.
            const int step = ((angle - last_ + 16384) & 32767) - 16384;
            turned_ = std::clamp(turned_ + step, 0, turns * 32768);
            rotation = turned_;
            moved.emit(fx12(turned_) / (turns * 32768));
        }
        last_ = angle;
    }

private:
    bool held_ = false;
    int last_ = 0;
    int turned_ = 0;
};
```

`x` and `y` say where the stylus is, measured from the middle of the wheel. A touch counts if it starts within 52
pixels of the middle, and the player then holds the wheel until the stylus is lifted, even if it slips outside.

`atan2Fx` turns `x` and `y` into an angle. duality counts a full turn as 32768 and not as 360, because the DS is much
faster with whole numbers. On each frame, the wheel turns by the difference from the angle before. When the stylus passes the point where the angles
start again from the beginning, that difference would come out as nearly a full turn the wrong way. The line
with `& 32767` always gives the shorter way round.

`moved` is a signal of our own. The wheel sends it with a number from 0 to 1 and knows nothing about clouds.
Connect it in the Signals tab: select `Crank`, press Connect beside `moved`, choose `Cloud`, and type `moveTo`.

Press F5. Jump the hill and the gap, get on the cloud, and drag the stylus (your mouse, on the PC) round the wheel. The
cloud goes up with the knight on it. A CharacterBody2D rides along with whatever it stands on, so we don't have to do
anything for that.

![The knight on the rising cloud beside the rock, with the wheel half turned on the bottom screen](images/crank.png){.ds-screens}

## The rope

The rope is the same idea in a straight line. Add a Node2D called `Rope` at (208, 320), and put the scene
`rope_picture` in it with Ctrl+Shift+A. Its script:

```{code-block} cpp
:caption: source/rope.h

#pragma once

#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/object/signal.h"

#include <algorithm>

/// A rope on the bottom screen, pulled down with the stylus. It stays where it is let go.
class Rope : public Node2D
{
    DL_NODE(Rope, Node2D)

public:
    /// How far down it can be pulled, in pixels.
    int length = 80;
    /// Emitted as it is pulled, with how far it is: 0 to 1.
    Signal<fx12> moved;

    void ready() override { top_ = position.y; }

    void process() override
    {
        const input::Touch &touch = input::touch();
        const fx12 y = touch.y + 256; // the bottom screen starts at y 256
        if (touch.pressed)
        {
            const fx12 x = touch.x - position.x;
            held_ = x > -28 && x < 28 && y > position.y - 28 && y < position.y + 28;
            grip_ = position.y - y;
        }
        if (!touch.held)
            held_ = false;
        if (!held_)
            return;
        position.y = std::clamp(y + grip_, position.y, top_ + length); // down only
        moved.emit((position.y - top_) / length);
    }

private:
    bool held_ = false;
    fx12 top_ = 0, grip_ = 0;
};
```

`grip_` remembers where on the handle the stylus came down, so the handle doesn't jump to the stylus. The rope only goes
down, because a gate that could drop again might shut on the knight.

Connect `Rope`'s `moved` to `moveTo` on `Gate`, and press F5. The whole play is there now, from the curtain to
the spotlight.

## Where to go from here

The wheel, the rope, and the scenery don't know about each other. That makes them easy to use again:

- Give a second `Scenery` a sideways `travel`, and the wheel moves a ferry.
- Connect one rope to two gates, with a `travel` of (0, 64) for the one that should close.
- Set `turns` to 5 for something heavy.

To put the game on a console, read [Sharing your game](../guides/sharing.md). On a DS, the knight takes one hand and the
stagehand the other, or you can give the stylus to a friend.

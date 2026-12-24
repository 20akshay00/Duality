# Lanterns and the wisp

The lanterns work like Falling Catch's treasure. Each is an area that notices the lamplighter walking
into it, made once as a scene and placed five times. The wisp is new: it drifts round a path, and
the path is drawn in the editor.

## A lantern as its own scene

Make a new scene and pick {doc}`Area3D <../reference/area3d>` as its root, through Other node....
Name it `Lantern`. Give it the `radius` 0.35 (its shape starts as a sphere), the `layer` 4 and the
`mask` 2. An area reports only what is on a layer in its `mask`, and the lamplighter is alone on
layer 2. With the mask at 1, every lantern would report the courtyard's own floor as it loads.

Drag `lantern.glb` onto `Lantern` and rename the instance `Model`, with the `scale` (1.5, 1.5, 1.5).
Add a Particles3D called `Sparks` at (0, 0.2, 0) with the `effect` `pickup`, `oneShot` on and
`emitting` off, for the sparks thrown up when it's picked up.

Attach a script with the class name `Lantern`:

```cpp
#pragma once

#include "duality/audio/audio.h"
#include "duality/nodes/3d/particles3d.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/tween.h"

/// A lantern waiting in the courtyard: picked up when the lamplighter walks into it.
class Lantern : public Area3D
{
    DL_NODE(Lantern, Area3D)

public:
    /// The lantern's model, shrunk away when it is picked up.
    NodeRef<Node3D> model;
    /// The sparks thrown up when it is picked up.
    NodeRef<Particles3D> sparks;
    /// Emitted once, when the lamplighter picks it up.
    Signal<Lantern &> collected;

    void ready() override
    {
        bodyEntered.connect<&Lantern::onBodyEntered>(this);
    }

private:
    void onBodyEntered(PhysicsBody3D &)
    {
        if (taken_)
            return;
        taken_ = true;
        audio::play("pickup");
        if (sparks)
        {
            sparks->emitting = true;
            sparks->restart();
        }
        if (model)
            createTween().tweenProperty(*model, "scale", Vector3{0, 0, 0}, 12).setTrans(Trans::Back).setEase(Ease::In);
        collected.emit(*this);
    }

    bool taken_ = false;
};
```

The lantern connects its own `bodyEntered` in `ready()`, the way Godot code calls `connect`, and
declares a signal of its own, `collected`. A signal is a member of type `Signal<...>`, and its
arguments are its type's: `collected` passes the lantern that was picked up. The tween shrinks the
model away over 12 frames, with the Back curve, which grows a little before it shrinks.

Point `model` at `Model` and `sparks` at `Sparks`, and save the scene as `lantern_pickup`. Its name
can't be `lantern`: scenes and models share the names that an instance uses, and the model already
has that one.

Back in `play`, add a Node3D called `Lanterns` and drag `lantern_pickup` onto it five times, from the
FileSystem panel's scenes. Name them `Lantern1` to `Lantern5` and place them:

| Lantern | Position |
|---|---|
| `Lantern1` | (-2.6, 0.05, -2.6) |
| `Lantern2` | (2.7, 0.05, -2.4) |
| `Lantern3` | (-2.7, 0.05, 0.8) |
| `Lantern4` | (2.6, 0.05, 0.9) |
| `Lantern5` | (0, 0, -4.6) |

The last one stands behind the back wall, on the grass, reached through the gap in the wall.

## Counting them

The scene's root keeps count. Attach a script to `Courtyard` with the class name `Courtyard`:

```cpp
#pragma once

#include "lamplighter.h"
#include "lantern.h"
#include "wisp.h"

#include "duality/core/debug.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

/// The game on the top screen: counts the lanterns picked up, and starts again when the wisp catches
/// the lamplighter.
class Courtyard : public Node3D
{
    DL_NODE(Courtyard, Node3D)

public:
    /// The player.
    NodeRef<Lamplighter> lamplighter;
    /// The wisp.
    NodeRef<Wisp> wisp;
    /// How many lanterns there are to pick up.
    int lanternCount = 5;

    /// Connected to each lantern's `collected`.
    void lanternCollected(Lantern &)
    {
        lit_++;
        debug::log("%d of %d lanterns", lit_, lanternCount);
    }

    /// Connected to the wisp's `caughtPlayer`.
    void wispCaught()
    {
        tree()->changeScene("play", Transition::fade(30));
    }

private:
    int lit_ = 0;
};
```

Select `Lantern1`, open the Signals tab, and connect `collected` to `lanternCollected` on
`Courtyard`. Do the same for the other four. It includes `wisp.h`, which comes next.

## The wisp on a path

A {doc}`Path3D <../reference/path3d>` is a curve through points, and a
{doc}`PathFollow3D <../reference/pathfollow3d>` child places itself `progress` metres along it.
Anything under the follower moves with it.

Add a Path3D called `Patrol` at (0, 0.6, 0), head height for the lamplighter, and turn `closed` on,
so the curve runs back to its first point. Give it four points, either in its `points` property or in
the 3D view, where Ctrl+click adds a point at the end and dragging moves one:

| Point | Position |
|---|---|
| 1 | (-2, 0, -2) |
| 2 | (2, 0, -2) |
| 3 | (2, 0, 1.2) |
| 4 | (-2, 0, 1.2) |

The curve is a loop round the well, passing each of the four lanterns inside the walls about 0.7
metres away. Points without handles are joined by straight lines. Drag a point's handles out in the
3D view to round the corners.

Add a PathFollow3D under `Patrol` called `Wisp`, with `rotates` off, as the wisp is round and needn't
face its way. Under it, add a Particles3D called `Glow` with the `effect` `wisp`, and an Area3D
called `Touch` with the `radius` 0.35, the `layer` 4 and the `mask` 2, as the lanterns have. Attach a
script to `Wisp`:

```cpp
#pragma once

#include "duality/nodes/3d/paths/path_follow3d.h"
#include "duality/nodes/3d/physics/area3d.h"
#include "duality/nodes/object/node_ref.h"

/// The wisp: drifts round its Path3D and catches the lamplighter it touches.
class Wisp : public PathFollow3D
{
    DL_NODE(Wisp, PathFollow3D)

public:
    /// How fast it drifts along the path, in metres per frame (0.02 is 1.2 m/s).
    /// @range 0 0.1 0.002
    fx12 speed = 0.02;
    /// The area that touches the lamplighter.
    NodeRef<Area3D> touch;
    /// Emitted when it touches the lamplighter.
    Signal<> caughtPlayer;

    void ready() override
    {
        if (touch)
            touch->bodyEntered.connect<&Wisp::onTouch>(this);
    }

    void process() override
    {
        progress += speed;
    }

private:
    void onTouch(PhysicsBody3D &) { caughtPlayer.emit(); }
};
```

`progress` wraps round at the end of a closed path, so adding to it forever is fine. Point `touch`
at `Touch`, connect the wisp's `caughtPlayer` to `wispCaught` on `Courtyard`, and point the
courtyard's `lamplighter` and `wisp` at their nodes.

Press F5. The wisp drifts round the well, 14.4 metres a lap at 1.2 metres a second. Walk into a
lantern and it shrinks away with a chime, and the PC host's terminal counts it. Let the wisp touch
the lamplighter and the courtyard fades and starts again. Each layer of a particle effect takes room
from one pool of 384 particles shared by every Particles3D, in blocks of 32, and a layer that finds no
room draws nothing.
That's why the lanterns have no glow of their own: five more layers would have left the wisp none.

# Lanterns and the wisp

The courtyard needs something to collect and something to run from. The lanterns work like Falling Catch's
treasure: areas that notice the lamplighter, made once as a scene and placed five times. The wisp is new. It
drifts round the well on a path that you draw in the editor.

## A lantern as its own scene

1. Make a new scene, click Other node..., and pick {doc}`Area3D <../reference/area3d>`. Name it `Lantern`.
2. Its shape starts as a sphere. Set its `radius` to 0.35.
3. In its `layer`, turn off 1 and turn on 3. In its `mask`, turn on 2, the lamplighter's layer. If the mask had layer
   1, every lantern would report the courtyard's floor as soon as the scene loads.
4. Drag `lantern.glb` onto `Lantern`, rename the instance `Model`, and set its `scale` to (1.5, 1.5, 1.5).
5. Add a Particles3D called `Sparks` at (0, 0.2, 0), with the `effect` `pickup`, `oneShot` on and `emitting` off. It
   waits until the script sets it off.

Attach a script with the class name `Lantern`, and fill it in:

```{code-block} cpp
:caption: source/lantern.h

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

Until now you connected signals in the editor. A script can do it too, and `ready()` connects the area's own
`bodyEntered` to `onBodyEntered`. Every lantern does this for itself, so you don't have to connect five of them by
hand.

The lantern also has a signal of its own. `Signal<Lantern &> collected;` declares it, and
`collected.emit(*this)` sends it, along with the lantern that was picked up. The tween shrinks the model away in 12
frames, and `Trans::Back` makes it swell a little first.

Save the file, set `Lantern`'s `model` to `Model` and `sparks` to `Sparks`, and save the scene as `lantern_pickup`.
(Not as `lantern`: scenes and models share one set of names, and the model already has that one.)

Back in `play`, add a Node3D called `Lanterns` and drag `lantern_pickup` onto it five times from the FileSystem
panel. Name them `Lantern1` to `Lantern5` and place them:

| Lantern | Position |
|---|---|
| `Lantern1` | (-2.6, 0.05, -2.6) |
| `Lantern2` | (2.7, 0.05, -2.4) |
| `Lantern3` | (-2.7, 0.05, 0.8) |
| `Lantern4` | (2.6, 0.05, 0.9) |
| `Lantern5` | (0, 0, -4.6) |

The last one stands on the grass behind the back wall. The way to it is through the gap in the wall.

## The wisp on a path

A {doc}`Path3D <../reference/path3d>` is a line through points, and a
{doc}`PathFollow3D <../reference/pathfollow3d>` inside it sits `progress` metres along that line. Raise `progress`
a little each frame and it travels, with everything inside it.

Draw the path first:

1. Add a Path3D under `Courtyard` called `Patrol`, at (0, 0.6, 0), about the height of the lamplighter's head.
2. Turn on `closed`, so the line runs back to its first point.
3. Give it the four points below. Type them into its `points` property, or Ctrl+click in the 3D view to add a point
   at the end and drag it into place.

| Point | Position |
|---|---|
| 1 | (-2, 0, -2) |
| 2 | (2, 0, -2) |
| 3 | (2, 0, 1.2) |
| 4 | (-2, 0, 1.2) |

The path goes once round the well and passes about 0.7 metres from each of the four lanterns inside the walls. Its
corners are sharp. To round one, drag its point's handles out in the 3D view.

Then the wisp:

1. Add a PathFollow3D under `Patrol` called `Wisp`, and turn `rotates` off. The wisp is round and needn't face the
   way it goes.
2. Under `Wisp`, add a Particles3D called `Glow` with the `effect` `wisp`.
3. Under `Wisp`, add an Area3D called `Touch`, with a `radius` of 0.35, and the same `layer` 3 and `mask` 2 as the
   lanterns.

Attach a script to `Wisp`, keep the class name, and fill it in:

```{code-block} cpp
:caption: source/wisp.h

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

`progress` starts again at 0 when it passes the end of a closed path, so the wisp can go round forever. Save the file
and set the wisp's `touch` to `Touch`.

## Counting them

The scene's root keeps count of the lanterns, and starts again when the wisp catches the lamplighter. Attach a script
to `Courtyard`, keep the class name, and fill it in:

```{code-block} cpp
:caption: source/courtyard.h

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

1. Save the file, and set `Courtyard`'s `lamplighter` and `wisp` to those two nodes.
2. Select `Lantern1`, open the Signals tab, and connect `collected` to `lanternCollected` on `Courtyard`. Do the same
   for the other four.
3. Select `Wisp` and connect `caughtPlayer` to `wispCaught` on `Courtyard`.

Press F5. The wisp drifts round the well, 14.4 metres a lap at 1.2 metres a second. Walk into a lantern and it
shrinks away with a chime, and the editor's Output panel counts it. Let the wisp touch the lamplighter, and the
courtyard fades and starts again.

![The lamplighter among the lanterns, with the wisp by the well](images/lanterns.png){.ds-screens}

You may wonder why the lanterns don't glow as the wisp does. All the Particles3D in the game share 384 particles,
handed out in blocks of 32 to each layer of an effect, and a layer that finds none left draws nothing. Five more
glows would have left none for the wisp.

It can't be stopped yet, though, and nothing tells the player how many lanterns are left. The bottom screen will do
both.

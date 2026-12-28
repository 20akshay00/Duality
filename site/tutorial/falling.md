# Things that fall

The mouse needs something to catch. Crockery should keep falling off the shelf for as long as the game lasts,
with a cactus among it now and then, so we can't place every piece in the scene by hand. The cat that pushes them
comes in a later chapter. For now we'll make one piece of crockery and one cactus, each as a small scene of its own, and let a script put copies of
them into the game.

## Crockery as its own scene

1. Make a new scene with Ctrl+N.
2. Click Other node... for the root and pick {doc}`Area2D <../reference/area2d>`, the same kind of node as the
   mouse. The two have to notice each other. Name it `Crockery`.
3. In the Inspector, set its `shape` to Circle and its `radius` to 9.
4. Drag `crockery.png` from the FileSystem panel onto `Crockery` in the Scene panel. As with the mouse, the editor
   adds a Sprite2D with that picture.
5. Set the sprite's `screens` to Both, because crockery starts on the top screen and ends on the bottom one.
6. Save the scene as `crockery` with Ctrl+S.

The crockery needs a script to make it fall. The cactus will fall the same way, so one script can serve both.
Right-click `Crockery`, choose Attach script, change the class name to `Falling` and press Create. Then fill the
file in:

```{code-block} cpp
:caption: source/falling.h

#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"

/// Something falling from the shelf: crockery (scenes/crockery) or a cactus
/// (scenes/cactus). It falls straight down and frees itself once it is past the bottom screen.
class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;
    /// True for a cactus: catching it costs a life instead of scoring.
    bool bad = false;
    /// The picture.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        position.y += speed;
        if (position.y > 448 + 16) // below the bottom screen (world y 256 to 448)
            queueFree();
    }
};
```

Every frame, `process()` moves the node down by `speed`. The world ends at y 448, where the bottom screen does,
and the extra 16 pixels are half the picture's height, so the crockery is out of sight before `queueFree()`
removes it.

`sprite` tells the script which node shows the picture. A `NodeRef<Sprite2D>` is a reference to another
node, a Sprite2D here, and you choose the node in the editor. Save `falling.h` and wait
until the Output panel says "Game types updated". The three fields then appear in the Inspector, because
they're public and have a `///` comment. Select `Crockery`, choose `Sprite` in its `sprite`
list, and save the scene again.

## The cactus

The cactus differs from the crockery in its picture and in `bad`:

1. Make another new scene, click Other node..., and this time pick `Falling`. Your own classes are in the list
   too, with a `#` after their names. Name the root `Cactus`.
2. Set `shape` to Circle and `radius` to 9 again, and tick `bad`.
3. Drag `cactus.png` onto `Cactus`, and set the new sprite's `screens` to Both.
4. Choose that sprite in `Cactus`'s `sprite` list.
5. Save the scene as `cactus`.

## Dropping them

Now the game itself. Double-click `play` in the FileSystem panel to go back to it, and add two nodes under
`Game`:

- a {doc}`Timer <../reference/timer>` called `DropTimer`, with a `waitTime` of 0.8 and `autostart` ticked. It
  will go off every 0.8 seconds from the moment the game starts.
- a Node2D called `Things`, which will hold whatever is falling.

Attach a script to `Game`, keep the class name `Game`, and fill it in:

```{code-block} cpp
:caption: source/game.h

#pragma once

#include "falling.h"

#include "duality/core/random.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/timer.h"

/// The game: drops crockery and cacti from the shelf and counts what the mouse catches.
class Game : public Node2D
{
    DL_NODE(Game, Node2D)

public:
    /// The scene each piece of crockery is made from.
    const SceneData *crockeryScene = nullptr;
    /// The scene each cactus is made from.
    const SceneData *cactusScene = nullptr;
    /// Where the falling things are added.
    NodeRef<Node2D> things;

    void ready() override
    {
        crockery_.init(*this, *crockeryScene);
        cacti_.init(*this, *cactusScene);
    }

    /// Connected to the timer's timeout: drops crockery, or one time in four a cactus.
    void dropSomething(Timer &)
    {
        Random &rng = Random::game();
        const bool cactus = rng.chance(1, 4);
        ScenePool<Falling> &pool = cactus ? cacti_ : crockery_;
        Falling *thing = pool.spawn(*things);
        thing->position = {rng.range(16, 240), 139};
        thing->speed = rng.fx(1_fx, 1.5_fx);
        if (!cactus)
            thing->sprite->frame = rng.range(0, 3); // cup, vase or clock
    }

private:
    ScenePool<Falling> crockery_;
    ScenePool<Falling> cacti_;
};
```

A copy of a scene in the running game is called an **instance**, and each one needs memory. The DS has 4 MB of
it for the whole game, so a `ScenePool` uses the same places over and over. `ready()` runs once as the scene
starts, and its two `init` calls tell each pool which scene to make instances of. A pool takes more places from
the scene's memory when all of its own are in use.

Each call to `dropSomething` then does the following:

- `rng.chance(1, 4)` is true one time in four, and that decides which pool to use.
- `spawn` makes an instance in a free place and adds it under `Things`.
- The new thing starts on the shelf, at y 139 and a random x, with a random speed between 1 and 1.5
  pixels a frame. The `_fx` makes a number an `fx12`.
- Crockery gets a random frame of its picture. `range(0, 3)` gives 0, 1 or 2, because the upper end isn't
  included. Those are the three whole things, and the broken ones come after them.

When a thing calls `queueFree()`, its place in the pool is free again at the end of that frame. A game that
never frees its things runs out of memory in the end, and stops with an error that lists its pools.

Save `game.h`, and set the three new fields of `Game` in the Inspector. A `const SceneData *` field is a scene,
chosen from a list of the project's scenes:

| Field | Value |
|---|---|
| `crockeryScene` | `crockery` |
| `cactusScene` | `cactus` |
| `things` | `Things` |

So far nothing calls `dropSomething`. The timer sends its `timeout`
[signal](../getting-started/key-concepts.md#signals) each time it goes off, and we can connect that to the
function:

1. Select `DropTimer` and open the Signals tab beside the Inspector.
2. Press Connect next to `timeout`. In the window that opens, `Game` is already chosen as the node to call.
3. Type `dropSomething` as the method and press Connect.

A connected function takes whatever the signal sends along, and `timeout` sends the timer. That's the
`Timer &` in `dropSomething`, which has no name because we don't use it.

Press F5. Crockery and cacti drop off the shelf, pass behind the hinge, and fall past the mouse and
out of the picture. Every play is different, because duality seeds `Random::game()` from the clock when the
game starts.

![Crockery and cacti falling from the shelf, past both screens](images/falling.png){.ds-screens}

## Catching

Everything still falls straight through the mouse, because an Area2D looks for nothing until you tell it what to
look for. Each one has a `layer`, which says what it is, and a `mask`, which says which layers it
notices. We'll use layer 1 for the mouse and layer 2 for everything that falls:

| Scene | Node | `layer` | `mask` |
|---|---|---|---|
| `play` | `Mouse` | 1 | 2 |
| `crockery` | `Crockery` | 2 | none |
| `cactus` | `Cactus` | 2 | none |

The mouse now notices falling things, and they notice nothing, which saves the DS from checking them against
each other. (To call the layers "mouse" and "falling" in the Inspector, name them in Project settings, on the
Collision layers tab.)

When something on a layer in its mask touches an Area2D, the area sends the signal `areaEntered`. Add a function
for it to `Game`, above `private:`, and add `#include "duality/core/debug.h"` at the top of the file:

```{code-block} cpp
:caption: source/game.h, above private:

    /// Connected to the mouse's areaEntered: something landed on the cushion.
    void caught(Area2D &area)
    {
        Falling *thing = area.as<Falling>();
        if (thing == nullptr || thing->isQueuedForFree())
            return;
        thing->queueFree();
        debug::log(thing->bad ? "a cactus!" : "crockery");
    }
```

Then select `Mouse` in the `play` scene and connect its `areaEntered` to `caught` on `Game`, the way you connected
the timer.

The signal sends the other area, which could be any Area2D. `area.as<Falling>()` gives it back as a `Falling`, or
gives `nullptr`, C++'s "no object", if it's something else. The second half of the `if` is there because
`queueFree()` removes a thing only at the end of the frame, and one that's already caught shouldn't count again.
`debug::log` prints a line in the editor's Output panel, and does the same from a DSi
([Testing on a DSi](../guides/dsi.md)).

Press F5 and catch a few. Each one disappears at the cushion, and the Output panel says what it was. The game
still doesn't care whether you catch a cup or a cactus, so next it gets a score and lives.

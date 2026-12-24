# Things that fall

In Godot you'd make the falling treasure its own scene and instantiate it from code whenever one should
appear. duality works the same way, with one difference that comes from the DS's 4 MB of main
memory. A game doesn't allocate memory while it plays, so the instances come from a pool whose size
you choose up front.

## Treasure as its own scene

Make a new scene with Ctrl+N. The treasure has to notice the cart's strip too, so its root is an
Area2D: click Other node..., pick {doc}`Area2D <../reference/area2d>`, and name it `Treasure`. Give
it the `shape` Circle with a `radius` of 9. Drag `treasure.png` onto it for its Sprite2D and set the
sprite's `screens` to Both, because it starts on the top screen and ends on the bottom one.

Attach a script to `Treasure`, but change the class name to `Falling`, because the fireball will use the
same script:

```cpp
#pragma once

#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/2d/physics/area2d.h"
#include "duality/nodes/object/node_ref.h"

/// Something falling from the ledge: treasure (scenes/treasure) or a fireball
/// (scenes/fireball). It falls straight down and frees itself once it is past the bottom screen.
class Falling : public Area2D
{
    DL_NODE(Falling, Area2D)

public:
    /// How fast it falls, in pixels per frame.
    fx12 speed = 1;
    /// True for a fireball: catching it costs a life instead of scoring.
    bool bad = false;
    /// The picture; treasure shows one of the texture's three frames.
    NodeRef<Sprite2D> sprite;

    void process() override
    {
        position.y += speed;
        if (position.y > 448 + 16) // below the bottom screen (world y 256 to 448)
            queueFree();
    }
};
```

`NodeRef<Sprite2D>` is how a script points at another node, like an `@export var sprite: Sprite2D`
in Godot. Every public field with a `///` comment shows up in the Inspector once the editor has
built the script, so save the scene as `treasure` (Ctrl+S), press F5 to build and close the game
again, then select `Treasure` and choose `Sprite` in its `sprite` list.

The fireball is the same thing with another picture. Make a new scene, pick Other node..., and this time
choose `Falling` itself. Your script types are in the list with a `#` after their names. Name the
root `Fireball`, tick `bad`, give it the same circle, add a Sprite2D with the texture `fireball` on Both
screens, point `sprite` at it, and save the scene as `fireball`.

## Dropping them

Back in `play` (double-click it in the FileSystem panel), add a {doc}`Timer <../reference/timer>`
called `DropTimer` under `Game`, with a `waitTime` of 0.8 seconds and `autostart` on, and a plain
Node2D called `Things` to hold what falls. Then attach a script to `Game`:

```cpp
#pragma once

#include "falling.h"

#include "duality/core/random.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_pool.h"
#include "duality/nodes/tree/timer.h"

/// The game: drops treasure and fireballs from the ledge and counts what the cart catches.
class Game : public Node2D
{
    DL_NODE(Game, Node2D)

public:
    /// The scene each piece of treasure is made from.
    const SceneData *treasureScene = nullptr;
    /// The scene each fireball is made from.
    const SceneData *fireballScene = nullptr;
    /// Where the falling things are added.
    NodeRef<Node2D> things;

    void ready() override
    {
        treasures_.init(*this, *treasureScene, 12);
        fireballs_.init(*this, *fireballScene, 6);
    }

    /// Connected to the timer's timeout: drops treasure, or one time in four a fireball.
    void dropSomething(Timer &)
    {
        Random &rng = Random::game();
        const bool fireball = rng.chance(1, 4);
        ScenePool<Falling> &pool = fireball ? fireballs_ : treasures_;
        if (pool.active() == pool.capacity())
            return;
        Falling *thing = pool.spawn(*things);
        thing->position = {rng.range(16, 240), -16};
        thing->speed = rng.fx(1_fx, 1.5_fx);
        if (!fireball)
            thing->sprite->frame = rng.range(0, 3); // coin, gem or crown
    }

private:
    ScenePool<Falling> treasures_;
    ScenePool<Falling> fireballs_;
};
```

A `const SceneData *` field is Godot's `PackedScene`. In the Inspector it's a list of the
project's scenes, so set `treasureScene` to `treasure`, `fireballScene` to `fireball`, and
`things` to `Things`. A `ScenePool` is where the instances come from. `init` takes room for
12 pieces of treasure and 6 fireballs out of the scene's memory as the game starts, and `spawn` loads
one into a free place and adds it under `Things`. When a coin calls `queueFree()`, its place goes back to the pool
at the end of the frame. Ask for a 13th piece while 12 are falling and the game stops with an error
that names the pool, which is why `dropSomething` checks first.

The timer's signal still has to reach `dropSomething`. Select `DropTimer`, open the Signals tab beside
the Inspector, and press Connect next to `timeout`. In the "Connect a signal" window the root, `Game`,
is already chosen. Type `dropSomething` as the method and press Connect. Methods take the signal's
arguments, a `Timer &` here, and the window offers a stub with the right ones if you haven't written
the method yet.

Press F5. Treasure and fireballs drop from the top of the screen, slip behind the hinge and
fall past the cart and off the bottom of the screen. `Random::game()` is seeded from the clock when the game starts, so
every play is different.

## Catching

Areas only report what they're told to look for. Every collision object is on some layers (`layer`)
and looks for others (`mask`), as bits. Put the cart on layer 1 with `mask` 2, and the treasure
and the fireball on `layer` 2 with an empty `mask`. Now the cart sees falling things, and they don't
look for anything themselves. (Project settings has a Collision layers tab, if you'd rather call
the layers "cart" and "falling".)

When something on a layer in its mask starts to overlap, an Area2D emits `areaEntered` with the
other area. Connect the cart's `areaEntered` to a new method on `Game` called `caught`, and add it
to the script:

```cpp
    /// Connected to the cart's areaEntered: something reached the rim.
    void caught(Area2D &area)
    {
        Falling *thing = area.as<Falling>();
        if (thing == nullptr || thing->isQueuedForFree())
            return;
        thing->queueFree();
        debug::log(thing->bad ? "a fireball!" : "treasure");
    }
```

`as<Falling>()` is Godot's `as` cast, a null pointer when the area isn't a `Falling`. The
`isQueuedForFree()` check keeps a coin from counting twice if it touches the strip again before the
end of the frame. `debug::log` (from `"duality/core/debug.h"`) prints to the editor's Output panel.

Press F5 and catch a few. Each one disappears into the cart and the Output panel names it. The
game now has everything except a reason to play, which is what the score and the lives are for.

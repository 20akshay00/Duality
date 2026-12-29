# Score, lives and a bit of bounce

Catching a cup should count for something, and a cactus should hurt. We'll put the score and the lives on
the screen, make the game speed up as you do well, and give each catch a sound and a little bounce. What you miss
will smash on the floor.

## Labels on a CanvasLayer

Text on the screen is a {doc}`Label <../reference/label>`. The labels go inside a
{doc}`CanvasLayer <../reference/canvaslayer>`, a node for things that stay put on the screen while a camera moves
over the world, such as a score or a health bar. This game has no camera, and Labels stay put anyway, but it keeps
everything of that kind in one place.

1. In `play`, add a CanvasLayer under `Game` and call it `Hud`, short for heads-up display.
2. Under `Hud`, add three Labels:

| Name | `position` | `align` | `color` |
|---|---|---|---|
| `Best` | (250, 172) | Right | `#F8D070` |
| `Score` | (6, 259) | Left | `#F8ECD0` |
| `Lives` | (250, 259) | Right | `#F89080` |

`Best` sits in the top screen's bottom-right corner, and the other two along the top of the bottom screen.

The script fills in the numbers. In `game.h`, add `#include "duality/nodes/2d/text/label.h"` at the top and four
fields after `things`:

```{code-block} cpp
:caption: source/game.h, after things

    /// Shows the score.
    NodeRef<Label> scoreLabel;
    /// Shows the lives left.
    NodeRef<Label> livesLabel;
    /// Shows the best score so far.
    NodeRef<Label> bestLabel;
    /// Lives at the start; a caught cactus takes one.
    int lives = 3;
```

The score itself is a private matter of the game's, and so is the function that shows everything. Put these in a
`private:` part at the end of the class:

```{code-block} cpp
:caption: source/game.h, at the end of the class

private:
    void showHud()
    {
        scoreLabel->format("Score %d", score_);
        livesLabel->format("Lives %d", lives);
        bestLabel->format("Best %d", 0); // the saved best comes in the last chapter
    }

    int score_ = 0;
```

`%d` marks where the number goes. `format` writes the text into memory the label already has, up to 47 characters,
so nothing is allocated. A label is redrawn only when its text changes, so showing the same score again costs next
to nothing.

`ready()` runs once as the scene starts. Give `Game` one, above `dropSomething`, so the numbers are there from the
start:

```{code-block} cpp
:caption: source/game.h, above dropSomething()

    void ready() override
    {
        showHud();
    }
```

Then let `caught` count in
place of its `debug::log` line:

```{code-block} cpp
:caption: source/game.h, in caught()

        thing->queueFree();
        if (thing->bad)
            lives--;
        else
            score_++;
        showHud();
```

Save the file. In the Inspector, set `Game`'s `scoreLabel`, `livesLabel` and `bestLabel` to the three labels, and
press F5. The score climbs with each catch and the lives drop with each cactus, down past zero for now.

![The score and the lives along the top of the room, the best score under the shelf](images/score.png){.ds-screens}

## Faster and faster

The game is as easy at 50 points as at none. Now that there's a score, the falling speed can follow it. In
`dropSomething`, replace the line that sets `thing->speed`:

```{code-block} cpp
:caption: source/game.h, in dropSomething()

        // Faster as the score grows, up to 3 pixels a frame.
        const fx12 speed = rng.fx(1_fx, 1.5_fx) + fx12(score_) / 16;
        thing->speed = speed < 3 ? speed : 3_fx;
```

Every 16 points add a pixel a frame. The limit of 3 keeps the crockery catchable, since that's also how fast
the mouse moves.

## A sound and a squash

The starter's sounds are in `sounds/`. A script plays one by its file name, without the extension. Add
`#include "duality/audio/audio.h"` to `game.h`, and in `caught` replace the `if` and `else` with:

```{code-block} cpp
:caption: source/game.h, in caught()

        if (thing->bad)
        {
            lives--;
            audio::play("hurt");
        }
        else
        {
            score_++;
            audio::play("catch");
            mouse->bounce();
        }
```

The bounce is the mouse's own business, so its code goes in `mouse.h`. It needs three more includes:
`"duality/nodes/2d/canvas/sprite2d.h"`, `"duality/nodes/object/node_ref.h"` and `"duality/nodes/tree/tween.h"`. Add
a field for the mouse's picture after `speed`:

```{code-block} cpp
:caption: source/mouse.h, after speed

    /// The picture, squashed for a moment on each catch.
    NodeRef<Sprite2D> sprite;
```

Then add the function after `process()`:

```{code-block} cpp
:caption: source/mouse.h, after process()

    /// Squashes the picture flat and lets it spring back.
    void bounce()
    {
        sprite->scale = {1.25_fx, 0.75_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 15).setTrans(Trans::Back).setEase(Ease::Out);
    }
```

It first squashes the picture, wider and flatter than normal. A **tween** then changes a property bit by bit over a
number of frames. This one brings `scale` back to (1, 1) in 15 frames, a quarter of a second. `Trans::Back` makes
it overshoot a little on the way, which gives the spring. (The DS can scale and rotate sprites itself, with
[32 settings](../onboarding/sprites.md) for each screen to share, and duality hands those out for you.)

The picture has two frames, one for each step, and now that the script has the sprite, the feet can run. In
`process()`, keep the position from before the move, and compare it at the end:

```{code-block} cpp
:caption: source/mouse.h, at the top of process()

        const fx12 before = position.x;
```

```{code-block} cpp
:caption: source/mouse.h, at the end of process()

        if (position.x != before)
            sprite->frame = ++steps_ / 5 % 2; // its feet run only while it moves
```

`steps_` counts the frames it has moved, and every five of them the picture changes. Declare it at the end of the
class:

```{code-block} cpp
:caption: source/mouse.h, at the end of the class

private:
    int steps_ = 0;
```

`Game` still needs to know the mouse. Add `#include "mouse.h"` at the top of `game.h` and one more field after
`things`:

```{code-block} cpp
:caption: source/game.h, after things

    /// The mouse, which bounces on a catch.
    NodeRef<Mouse> mouse;
```

Save both files. In the Inspector, set `Game`'s `mouse` to `Mouse`, and `Mouse`'s `sprite` to its Sprite2D.

Press F5. Each catch lands with a sound and a squash of the cushion, and a cactus with a thud.

## A smash on the floor

What the mouse misses still falls out of the picture, and there's a floor to hit. The frames for that are already in
the art. `crockery.png` has its three things whole and then the same three in pieces, and `cactus.png` has one of each.

In `falling.h`, include `"duality/audio/audio.h"` and `"duality/nodes/tree/tween.h"`, and add a field after `sprite`:

```{code-block} cpp
:caption: source/falling.h, after sprite

    /// How many of the picture's frames show it whole. The same number follow with it in pieces.
    int wholeFrames = 1;
```

Then replace `process()`, and add the `private:` part below it:

```{code-block} cpp
:caption: source/falling.h, in place of process()

    void process() override
    {
        if (!falling_)
            return;
        position.y += speed;
        if (position.y >= 420) // the rug
            smash();
    }

private:
    void smash()
    {
        falling_ = false;
        sprite->frame += wholeFrames;
        audio::play("smash");
        createTween().tweenInterval(40).tweenCallback<&Falling::queueFree>(this);
    }

    bool falling_ = true;
```

Adding `wholeFrames` to the frame goes from the whole thing to its own pieces. The tween changes no property this time.
It waits 40 frames, so the pieces can be seen, and then calls `queueFree`.

Save the file, open the `crockery` scene, and set `Crockery`'s `wholeFrames` to 3. The cactus keeps the 1 it has.

Press F5 and let something fall past the mouse. It breaks on the rug, and the pieces are gone a moment later. A miss
costs nothing but the crockery. So far nobody is to blame for all this, and the next chapter brings in the cat.

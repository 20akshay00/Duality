# Score, lives and a bit of bounce

Catching treasure should count for something, and a fireball should hurt. We'll put the score and the lives on
the screen, make the game speed up as you do well, and give each catch a sound and a little bounce.

## Labels on a CanvasLayer

Text on the screen is a {doc}`Label <../reference/label>`. The labels go inside a
{doc}`CanvasLayer <../reference/canvaslayer>`, a node for things that stay put on the screen while a camera moves
over the world, such as a score or a health bar. This game has no camera, and Labels stay put anyway, but it keeps
everything of that kind in one place.

1. In `play`, add a CanvasLayer under `Game` and call it `Hud`, short for heads-up display.
2. Under `Hud`, add three Labels:

| Name | `position` | `align` | `font` | `color` |
|---|---|---|---|---|
| `Best` | (250, 172) | Right | `alagard` | `#F8D070` |
| `Score` | (6, 259) | Left | `alagard` | `#F8ECD0` |
| `Lives` | (250, 259) | Right | `alagard` | `#F89080` |

`Best` sits in the top screen's bottom-right corner, and the other two along the top of the bottom screen.
`alagard` is the font in the starter's `fonts/` folder.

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
    /// Lives at the start; a caught fireball takes one.
    int lives = 3;
```

The score itself is a private matter of the game's, and so is the function that shows everything. Put these in the
`private:` part, beside the two pools:

```{code-block} cpp
:caption: source/game.h, in private:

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

Call `showHud()` at the end of `ready()`, so the numbers are there from the start. Then let `caught` count in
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
press F5. The score climbs with each treasure and the lives drop with each fireball, down past zero for now.

![The score and the lives along the top of the mine, the best score under the dragon](images/score.png){.ds-screens}

## Faster and faster

The game is as easy at 50 points as at none. Now that there's a score, the falling speed can follow it. In
`dropSomething`, replace the line that sets `thing->speed`:

```{code-block} cpp
:caption: source/game.h, in dropSomething()

        // Faster as the score grows, up to 3 pixels a frame.
        const fx12 speed = rng.fx(1_fx, 1.5_fx) + fx12(score_) / 16;
        thing->speed = speed < 3 ? speed : 3_fx;
```

Every 16 points add a pixel a frame. The limit of 3 keeps the treasure catchable, since that's also how fast
the cart moves.

## A sound and a squash

The starter's three sounds are in `sounds/`. A script plays one by its file name, without the extension. Add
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
            cart->bounce();
        }
```

The bounce is the cart's own business, so its code goes in `cart.h`. It needs three more includes:
`"duality/nodes/2d/canvas/sprite2d.h"`, `"duality/nodes/object/node_ref.h"` and `"duality/nodes/tree/tween.h"`. Add
a field for the cart's picture after `speed`:

```{code-block} cpp
:caption: source/cart.h, after speed

    /// The picture, squashed for a moment on each catch.
    NodeRef<Sprite2D> sprite;
```

Then add the function after `process()`:

```{code-block} cpp
:caption: source/cart.h, after process()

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

`Game` still needs to know the cart. Add `#include "cart.h"` at the top of `game.h` and one more field after
`things`:

```{code-block} cpp
:caption: source/game.h, after things

    /// The cart, which bounces on a catch.
    NodeRef<Cart> cart;
```

Save both files. In the Inspector, set `Game`'s `cart` to `Cart`, and `Cart`'s `sprite` to its Sprite2D.

Press F5. Each treasure lands with a sound and a squash of the cart, and a fireball with a thud. The lives still go
below zero, so the next chapter ends the game when they run out.

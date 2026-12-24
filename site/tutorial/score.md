# Score, lives and a bit of bounce

A score needs text on the screen, and a catch should be heard and seen. Both are small on the DS
side, but each works a little differently from Godot.

## Labels on a CanvasLayer

Add a {doc}`CanvasLayer <../reference/canvaslayer>` under `Game` and call it `Hud`. Its children
stay where you put them when a camera scrolls the world. This game has no camera, but the HUD
(heads-up display) belongs there anyway, so it keeps working if you add one later. Under `Hud`, add
three {doc}`Label <../reference/label>`s:

| Name | `position` | `align` | `font` | `color` |
|---|---|---|---|---|
| `Best` | (250, 172) | Right | `alagard` | `#F8D070` |
| `Score` | (6, 259) | Left | `alagard` | `#F8ECD0` |
| `Lives` | (250, 259) | Right | `alagard` | `#F89080` |

`Best` sits in the top screen's bottom-right corner, and the other two along the top of the bottom
screen. `alagard` is the font in the starter's `fonts/` folder; without one, a Label uses the engine's own.
A Label is drawn into tiles on a background layer of its own, once, and drawn again only
when its text changes, so setting the same text every frame costs nothing.

In `game.h`, add `#include "duality/nodes/2d/text/label.h"` and the fields for the three labels and
the lives, and a private `score_` and `showHud()`:

```cpp
    /// Shows the score.
    NodeRef<Label> scoreLabel;
    /// Shows the lives left.
    NodeRef<Label> livesLabel;
    /// Shows the best score so far.
    NodeRef<Label> bestLabel;
    /// Lives at the start; a caught fireball takes one.
    int lives = 3;
```

```cpp
private:
    void showHud()
    {
        scoreLabel->format("Score %d", score_);
        livesLabel->format("Lives %d", lives);
        bestLabel->format("Best %d", 0); // the saved best comes in the last chapter
    }

    int score_ = 0;
```

`format` takes a `printf` format and writes into the label's own text, which holds 47
characters, so no string is allocated. Call `showHud()` at the end of
`ready()`, and let `caught` count instead of log:

```cpp
        thing->queueFree();
        if (thing->bad)
            lives--;
        else
            score_++;
        showHud();
```

Point the three label fields at `Hud/Score`, `Hud/Lives` and `Hud/Best` in the Inspector and press
F5. The score climbs with each treasure and the lives drop with each fireball, down past zero for now.

## A sound and a squash

Sounds are played by name, their path under `sounds/` without the extension. The build turned the
three OGG files into DS samples, so a catch is one line. Add `#include "duality/audio/audio.h"` and
play them in `caught`:

```cpp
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

`cart` is one more field, a `NodeRef<Cart>` pointing at `Cart` (with `#include "cart.h"` at
the top). The bounce belongs to the cart, so it goes in `cart.h`, with a `sprite` field set to
the cart's Sprite2D:

```cpp
    /// The picture, squashed for a moment on each catch.
    NodeRef<Sprite2D> sprite;
```

```cpp
    /// Squashes the picture flat and lets it spring back.
    void bounce()
    {
        sprite->scale = {1.25_fx, 0.75_fx};
        createTween().tweenProperty(*sprite, "scale", Vector2{1, 1}, 15).setTrans(Trans::Back).setEase(Ease::Out);
    }
```

The includes are `"duality/nodes/2d/canvas/sprite2d.h"`, `"duality/nodes/object/node_ref.h"` and
`"duality/nodes/tree/tween.h"`. A tween is the same idea as Godot's: the sprite's `scale` goes back
from wide and flat to (1, 1) over 15 frames, overshooting a little on the way (`Trans::Back`). The
last argument counts frames instead of seconds, as `process()` does. On the DS, a scaled sprite
uses one of the screen's 32 rotation and scale settings, shared by every sprite turned and scaled
the same way, and the engine hands them out for you (the course's
[sprite chapter](../onboarding/sprites.md) has the details).

Press F5. Each treasure lands with a click and a squash of the cart, and a fireball with a thud. The
lives still go below zero, so the next chapter ends the game when they run out.

# Game over, and a best score that stays

Three cacti should end the game. The player then needs to see how it went and have a way to try again, and a
score worth beating should still be there tomorrow.

## The game-over scene

The end is a scene of its own, which replaces `play` when the lives run out:

1. Make a new scene, click 2D scene, and call the root `GameOver`.
2. Add the same two backgrounds as in `play`: `Shelf` with the texture `shelf`, and `Room` with the texture `room`,
   the `position` (0, 256) and `screens` set to Bottom.
3. Add a Sprite2D called `Cat` at (128, 120), with the texture `cat` and `frame` 2. It sits on the shelf and doesn't
   look sorry.
4. Add four Labels under the root, each with `align` Center:

| Name | `text` | `position` | `color` |
|---|---|---|---|
| `Title` | Game over | (128, 172) | `#F8ECD0` |
| `Score` | | (128, 259) | `#F8ECD0` |
| `Best` | | (128, 280) | `#F8D070` |
| `Again` | Tap or press Start to play again | (128, 416) | `#F8ECD0` |

5. Add an {doc}`AudioStreamPlayer <../reference/audiostreamplayer>` called `Jingle`, choose `game_over` as its
   `stream`, and tick `autoplay`, so the jingle starts with the scene.
6. Save the scene as `game_over`.

If you move the labels, mind the space between them. Text is drawn in tiles of 8 by 8 pixels, so Labels too close
together vertically cut each other off. `Score` and `Best` are 21 pixels apart, which is safe.

## Ending the game

A scene change removes every node of the old scene, and the score with them. The game-over scene still has to show
it, so the score goes in a variable outside any node. Make a new file `source/high_score.h` in your code editor:

```{code-block} cpp
:caption: source/high_score.h

#pragma once

inline int lastScore = 0; // the score of the game that just ended, for the game-over scene
```

`inline` lets every script that includes this file share the one variable.

Now the game's end. In `game.h`, include `"duality/nodes/tree/scene_tree.h"` and `"high_score.h"`, and add these to
the `private:` part:

```{code-block} cpp
:caption: source/game.h, in private:

    void endGame()
    {
        over_ = true;
        lastScore = score_;
        tree()->changeScene("game_over", Transition::fade(30));
    }

    bool over_ = false;
```

`changeScene` fades the screens to black over 30 frames, frees the whole `play` scene, loads `game_over`, and fades
back in. Things keep falling during the fade, and `over_` is there so that they no longer count. Call `endGame()`
from `caught` when the last life goes:

```{code-block} cpp
:caption: source/game.h, in caught()

        thing->queueFree();
        if (thing->bad)
        {
            lives--;
            audio::play("hurt");
            if (lives == 0)
                endGame();
        }
```

Then check `over_` in `caught`, and in `process()`, so that the cat stops too:

```{code-block} cpp
:caption: source/game.h, the first check in caught()

        if (thing == nullptr || thing->isQueuedForFree() || over_)
            return;
```

```{code-block} cpp
:caption: source/game.h, the first check in process()

        if (over_ || !cat->idle())
            return;
```

## Playing again

The game-over scene has a score to show and a tap to wait for. In `game_over`, attach a script to `GameOver`, keep
the class name, and fill it in:

```{code-block} cpp
:caption: source/game_over.h

#pragma once

#include "high_score.h"

#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/scene_tree.h"

/// The game-over screen: shows the score and starts a new game on Start or a tap.
class GameOver : public Node2D
{
    DL_NODE(GameOver, Node2D)

public:
    /// Shows the score of the game that ended.
    NodeRef<Label> scoreLabel;
    /// Shows the best score.
    NodeRef<Label> bestLabel;

    void ready() override
    {
        scoreLabel->format("You caught %d", lastScore);
    }

    void process() override
    {
        if (input::pressed("again") || input::touch().pressed)
            tree()->changeScene("play", Transition::fade(20));
    }
};
```

1. Save the file, and set `GameOver`'s `scoreLabel` to `Score` and its `bestLabel` to `Best`.
2. In Project settings, on the Input map tab, add the action `again` on Start and A.
3. Press F5 and lose on purpose.

The screens fade, the jingle plays, and a tap starts a new game. It has three lives and no points, because `play` is
loaded again from its file.

## Saving the best score

What the game should remember goes in a struct, a plain group of values. `DL_SAVE` after it lists the ones to save.
Add both to `high_score.h`, with the `#include` at the top:

```{code-block} cpp
:caption: source/high_score.h

#include "duality/save/save.h"

/// What the game keeps between sessions: the best score so far.
struct HighScore
{
    int best = 0;
};
DL_SAVE(HighScore, best)

inline HighScore highScore; // loaded by the game as it starts, stored when it is beaten
```

The values are saved by name. If a later version of your game adds one, old saves still load, and the new value
keeps its default.

Three places in `game.h` use it:

1. At the top of `ready()`, add `save::load(highScore);`. The first time, there is no save yet, and `highScore`
   keeps its 0.
2. In `showHud()`, show `highScore.best` where the 0 was.
3. In `endGame()`, before the scene change, store the score if it beats the best:

```{code-block} cpp
:caption: source/game.h, in endGame()

        if (score_ > highScore.best)
        {
            highScore.best = score_;
            save::store(highScore);
        }
```

`save::store` writes a file to the SD card the game runs from, or to your user folder when you play on the PC. The
game waits for the card, long enough to miss a frame, so store at a moment when nobody will notice. Here
the screen is about to fade. The course has more on [saves](../onboarding/input.md).

The game-over scene can now say how the score compares. Add this at the end of its `ready()`:

```{code-block} cpp
:caption: source/game_over.h, at the end of ready()

        if (lastScore > 0 && lastScore == highScore.best)
            bestLabel->setText("A new best!");
        else
            bestLabel->format("Best %d", highScore.best);
```

![The game-over screen after a new best](images/game-over.png){.ds-screens}

Press F5, set a score, close the game, and start it again. The best is still there.

That's the whole game, and `tutorials/falling_catch` has the finished version to compare with. Next, make a
platformer that scrolls, [Toy Theatre](../tutorial-scrolling/index.md), or a small game in 3D,
[Lantern Courtyard](../tutorial-3d/index.md). You can also give this one something new with a guide, such as
[enemies that find their way](../guides/navigation.md).

# Game over, and a best score that stays

The game needs an end, a screen that says how it went, and a way back. Then the best score should
survive switching the DS off, which takes one struct.

## The game-over scene

Make a new scene with a 2D root called `GameOver`. Give it the same two backgrounds as `play` (the
`Cavern` on the top screen, the `Mine` at (0, 256) on the bottom one), and four Labels straight
under the root, each with `align` Center:

| Name | `text` | `position` | `font` | `color` |
|---|---|---|---|---|
| `Title` | Game over | (128, 4) | `alagard` | `#F8ECD0` |
| `Score` | | (128, 259) | `alagard` | `#F8ECD0` |
| `Best` | | (128, 280) | `alagard` | `#F8D070` |
| `Again` | Tap or press Start to play again | (128, 304) | `alagard` | `#F8ECD0` |

Add an {doc}`AudioStreamPlayer <../reference/audiostreamplayer>` called `Jingle` with the `stream`
`game_over` and `autoplay` on, so the jingle starts with the scene. Save the scene as `game_over`.

The score has to get from one scene to the next. When the scene changes, the old scene's nodes are
gone, so it goes in a global. Make a header `source/high_score.h` by hand (scripts aren't the only
headers a game can have):

```cpp
#pragma once

inline int lastScore = 0; // the score of the game that just ended, for the game-over scene
```

`inline` lets every script that includes the header share the one variable. Back in `Game`, end the
game when the last life goes. Add a private `over_` flag and `endGame()`, and include
`"duality/nodes/tree/scene_tree.h"` and `"high_score.h"`:

```cpp
    void endGame()
    {
        over_ = true;
        lastScore = score_;
        tree()->changeScene("game_over", Transition::fade(30));
    }

    bool over_ = false;
```

In `caught`, after `lives--`, call `endGame()` when `lives == 0`, and return early from both `caught`
and `dropSomething` when `over_` is set, because things keep falling during the 30 frames the screen
takes to fade to black. `changeScene` frees the whole `play` scene once the screens are dark, loads
`game_over`, and fades back in.

The game-over scene needs a script of its own. Attach one to `GameOver`:

```cpp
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

Point its fields at `Score` and `Best`, and add the action `again` on Start and A in the Input map.
Press F5 and lose on purpose. The screens fade, the jingle plays, and a tap starts a fresh game with
three lives, because `play` is loaded again from its file.

## Saving the best score

Save data in duality is a plain struct. `DL_SAVE` lists the fields to keep, which lets the engine
write them by name, so a save from an older version of the game still loads after you add a field.
Add the struct to `high_score.h`:

```cpp
#include "duality/save/save.h"

/// What the game keeps between sessions: the best score so far.
struct HighScore
{
    int best = 0;
};
DL_SAVE(HighScore, best)

inline HighScore highScore; // loaded by the game as it starts, stored when it is beaten
```

`Game` loads it at the top of `ready()` with `save::load(highScore)`. With no save yet, `highScore`
keeps its defaults. `showHud()` shows `highScore.best` instead of 0, and `endGame()` stores a new
best before changing the scene:

```cpp
        if (score_ > highScore.best)
        {
            highScore.best = score_;
            save::store(highScore);
        }
```

A store writes a file on the SD card the game runs from (the DSi's own, or a flashcart's on a DS),
or in your user folder on the PC host. It takes long enough to drop a frame, so it belongs at a moment like this one, while the screen fades
anyway. The course's [input and saves chapter](../onboarding/input.md) measures it.

On the game-over screen, `ready()` can now tell a new best from an old one:

```cpp
        if (lastScore > 0 && lastScore == highScore.best)
            bestLabel->setText("A new best!");
        else
            bestLabel->format("Best %d", highScore.best);
```

![The game-over screen after a new best](images/game-over.png)

Press F5, set a score, close the game and start it again. The best is still there. That's the whole
game, and `tutorials/falling_catch` has the finished version to compare with. The guides cover what
this game didn't need, such as [enemies that find their way](../guides/navigation.md).

The next tutorial, [Lantern Courtyard](../tutorial-3d/index.md), makes a small game in 3D.

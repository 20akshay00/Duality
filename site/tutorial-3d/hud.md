# The flare and the end

The bottom screen gets a scene of its own: the counts, the time and a button to flare. Each of the
DS's two 2D engines runs its own scene tree here, one for the courtyard and one for this scene, and
the button has to reach across to the other tree.

## A second scene for the bottom screen

Make a new scene with 2D scene as its root and name the root `Hud`. In the canvas toolbar's scene
button, choose Bottom screen. A one-screen scene has its own world from (0, 0), and the courtyard
keeps running on the top screen while it's loaded.

The bottom screen shows a picture and text, and no 3D. In the same menu, choose This scene's own plan
and set BG0 to Debug (the engine's own debug text), BG1 to Labels, for the text, BG2 to Off, and BG3
to an Image layer named `Back`, for the picture. Then add
these nodes:

| Node | Type | Properties |
|---|---|---|
| `Night` | {doc}`Background2D <../reference/background2d>` | `texture` hud, `layer` Back |
| `Lanterns` | {doc}`Label <../reference/label>` | `position` (8, 6), `color` #ffd060 |
| `Time` | Label | `position` (248, 6), `align` Right, `color` #e0e8ff |
| `Best` | Label | `position` (248, 22), `align` Right, `color` #a0a8d0 |
| `Flare` | {doc}`TextureButton <../reference/texturebutton>` | `texture` flare_button, `position` (128, 92) |
| `Hint` | Label | `text` "Tap the lantern to flare", `position` (128, 128), `align` Center |
| `Cooldown` | {doc}`Timer <../reference/timer>` | `waitTime` 4, `oneShot` on |

A TextureButton draws itself from one image whose frames are its states. `flare_button.png` holds
four 64 x 64 frames side by side, normal, pressed, focused and disabled, and its
`flare_button.import.json` says the frame size. The DS draws it as a hardware sprite, which is why
it can't be wider than 64 pixels.

Save it as `hud`. In Project > Project settings, on the General tab, the start scene is `play`, which
takes one screen, so a second field appears below it, Other screen. Choose `hud`. F5 now starts both.

## Reaching the other screen

Add the action `flare` on A in the Input map, then attach a script to `Hud`:

```cpp
#pragma once

#include "best_time.h"
#include "courtyard.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/gui/texture_button.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/nodes/tree/timer.h"

/// The bottom screen: the lanterns lit, the time, the best time, and the flare button, which reaches
/// the courtyard on the top screen.
class Hud : public Node2D
{
    DL_NODE(Hud, Node2D)

public:
    /// Shows the lanterns lit so far.
    NodeRef<Label> lanternsLabel;
    /// Shows the time taken so far.
    NodeRef<Label> timeLabel;
    /// Shows the best time.
    NodeRef<Label> bestLabel;
    /// The flare button, disabled while it cools down.
    NodeRef<TextureButton> flareButton;
    /// A one-shot timer: how long the button stays disabled after a flare.
    NodeRef<Timer> cooldown;

    void process() override
    {
        if (input::pressed("flare"))
            flareButton->press(); // A works as the button too
        Courtyard *game = courtyard();
        if (game == nullptr)
            return;
        lanternsLabel->format("Lanterns %d / %d", game->lanternsLit(), game->lanternCount);
        showTime(*timeLabel, "Time", game->framesTaken());
        if (bestTime.frames > 0)
            showTime(*bestLabel, "Best", bestTime.frames);
    }

    /// Connected to the flare button's `pressed`.
    void onFlarePressed()
    {
        if (Courtyard *game = courtyard())
            game->flare();
        flareButton->disabled = true;
        cooldown->start();
    }

    /// Connected to the cooldown's `timeout`.
    void onCooledDown(Timer &)
    {
        flareButton->disabled = false;
    }

private:
    /// The courtyard is the root of the scene on the top screen, in the other engine's tree.
    static Courtyard *courtyard()
    {
        Node *root = app::stage().tree(Screen::Top).root();
        return root ? root->as<Courtyard>() : nullptr;
    }

    static void showTime(Label &label, const char *what, int frames)
    {
        const int tenths = frames / 6; // 60 frames a second
        label.format("%s %d.%d s", what, tenths / 10, tenths % 10);
    }
};
```

`app::stage()` holds both trees, and `tree(Screen::Top)` is whichever runs on the top screen. Its root
is the courtyard's root node, and `as<Courtyard>()` checks its type, giving `nullptr` if it isn't one.
The HUD asks again each frame instead of keeping the
pointer, because the courtyard's nodes are freed and made again when its scene restarts.

`press()` presses the button as a tap would, so A and the stylus go through the same path. A disabled
button can't be pressed, so the timer is all the cooldown needs. Point the fields at their nodes and
connect `Flare`'s `pressed` to `onFlarePressed` and `Cooldown`'s `timeout` to `onCooledDown`.

## The flare

The lamplighter raises its lantern. Add `flare()` to `Lamplighter`, and a field for the sparks:

```cpp
    /// The burst of sparks from the lantern on a flare.
    NodeRef<Particles3D> sparks;

    /// Raises the lantern: plays "Flare", throws the sparks and plays the sound.
    void flare()
    {
        flaring_ = true;
        if (player)
            player->play("Flare", 0.05);
        if (sparks)
        {
            sparks->emitting = true;
            sparks->restart();
        }
        audio::play("flare");
    }
```

`Flare` plays once, because `models/lamplighter.import.json` lists it in `playOnce`. `animate()` lets it
finish before going back to walking, with this at its top (and `bool flaring_ = false;` beside
`moving_`):

```cpp
        if (flaring_ && std::strcmp(player->currentAnimation(), "Flare") == 0 && player->isPlaying())
            return; // the flare plays to its end
        flaring_ = false;
```

Add a Particles3D called `Sparks` beside `Glow` under the `Lamp` bone, at (0, 0.13, 0), with the
`effect` flare, `oneShot` on and `emitting` off, and point `sparks` at it.

The wisp is pushed back along its path and stays harmless for two seconds. Add to `Wisp`:

```cpp
    /// How far back along the path a flare pushes it, in metres.
    /// @range 0 10 0.25
    fx12 pushBack = 3;
    /// How long it stays harmless after a flare, in frames (60 a second).
    int scaredFrames = 120;

    /// Pushes it back along the path, harmless until `scaredFrames` have passed.
    void flare()
    {
        if (scared_)
            return;
        scared_ = true;
        Tween &t = createTween();
        t.tweenProperty(*this, "progress", progress - pushBack, 30).setTrans(Trans::Cubic).setEase(Ease::Out);
        t.tweenInterval(scaredFrames - 30);
        t.tweenCallback<&Wisp::calm>(this);
    }

    /// True while a flare keeps it harmless.
    bool scared() const { return scared_; }
```

with `void calm() { scared_ = false; }` and `bool scared_ = false;` under `private:`. Its `process()`
adds `speed` only while it isn't scared, so the tween has `progress` to itself, and `onTouch` emits
`caughtPlayer` only then. One tween does the whole flare: it pulls `progress` back over 30 frames, waits,
and calls `calm`.

## The end and the best time

The save keeps the fastest time, in a file of its own, `best_time.h`:

```cpp
#pragma once

#include "duality/save/save.h"

/// What the game keeps between sessions: the fastest time to light all five lanterns.
struct BestTime
{
    int frames = 0; // 0: not done yet
};
DL_SAVE(BestTime, frames)

inline BestTime bestTime; // loaded as the courtyard starts, stored when it is beaten
inline bool lastWon = false; // how the last game ended, for the end scene
inline int lastFrames = 0;   // and how long it took
```

The courtyard now counts frames, flares on request, and ends the game either way. Its whole script:

```cpp
#pragma once

#include "best_time.h"
#include "lamplighter.h"
#include "lantern.h"
#include "wisp.h"

#include "duality/app.h"
#include "duality/audio/audio.h"
#include "duality/nodes/object/node_ref.h"
#include "duality/save/save.h"

/// The game on the top screen: counts the lanterns picked up and the time taken, flares on request,
/// and ends when all are lit or the wisp catches the lamplighter.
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
    /// How near the wisp must be for a flare to push it back, in metres.
    /// @range 0 10 0.25
    fx12 flareReach = 3;

    void ready() override
    {
        save::load(bestTime); // with no save yet, bestTime keeps its defaults
    }

    void process() override
    {
        if (!over_)
            frames_++;
    }

    /// Connected to each lantern's `collected`.
    void lanternCollected(Lantern &)
    {
        lit_++;
        if (lit_ == lanternCount)
            end(true);
    }

    /// Connected to the wisp's `caughtPlayer`.
    void wispCaught()
    {
        end(false);
    }

    /// Called by the flare button on the other screen: the lamplighter raises its lantern, and a wisp
    /// within `flareReach` is pushed back.
    void flare()
    {
        if (over_ || !lamplighter)
            return;
        lamplighter->flare();
        if (wisp && (wisp->globalPosition() - lamplighter->globalPosition()).length() < flareReach)
            wisp->flare();
    }

    /// Lanterns picked up so far.
    int lanternsLit() const { return lit_; }
    /// Frames since the game started (60 a second).
    int framesTaken() const { return frames_; }

private:
    void end(bool won)
    {
        if (over_)
            return;
        over_ = true;
        lastWon = won;
        lastFrames = frames_;
        audio::play(won ? "lit" : "caught");
        if (won && (bestTime.frames == 0 || frames_ < bestTime.frames))
        {
            bestTime.frames = frames_;
            save::store(bestTime);
        }
        app::stage().changeScene("end", Transition::fade(40));
    }

    int lit_ = 0;
    int frames_ = 0;
    bool over_ = false;
};
```

`app::stage().changeScene("end", ...)` loads a scene that covers both screens, so it replaces the
courtyard and the HUD together. The time is counted in frames, which is exact, and turned into seconds
only to be shown.

The end scene is a both-screens 2D scene with a root of type `EndScreen`, the `hud` picture on each
screen (two Background2D nodes, one with `screens` Top, one with `screens` Bottom at (0, 256)), and
four Labels: `Title`, `Time` and `Best` on the top screen, and "Press START to play again" on the
bottom one. Give it the same plan of its own as the HUD. It needs a VRAM recipe of its own too: the
project's, `3DBigTextures`, gives the main engine's 2D layers too little memory for a full-screen
picture. The editor has no field for a scene's recipe yet, so add the line at the top of
`scenes/end.scene.json`:

```json
  "vramRecipe": "2D",
```

The stage changes the recipe as it loads the scene, while the screens are faded out, and changes it
back when the courtyard returns. Its script:

```cpp
#pragma once

#include "best_time.h"

#include "duality/app.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/text/label.h"
#include "duality/nodes/object/node_ref.h"

/// The end of a game, on both screens: how it ended, the time and the best time; Start or A plays again.
class EndScreen : public Node2D
{
    DL_NODE(EndScreen, Node2D)

public:
    /// Says how the game ended.
    NodeRef<Label> titleLabel;
    /// Shows the time taken, or how many lanterns were lit.
    NodeRef<Label> timeLabel;
    /// Shows the best time.
    NodeRef<Label> bestLabel;

    void ready() override
    {
        titleLabel->setText(lastWon ? "All five lanterns lit" : "The wisp caught you");
        const int tenths = lastFrames / 6;
        if (lastWon)
            timeLabel->format("Time %d.%d s", tenths / 10, tenths % 10);
        else
            timeLabel->setText("Flare when the wisp comes near");
        const int best = bestTime.frames / 6;
        if (bestTime.frames > 0)
            bestLabel->format("Best %d.%d s", best / 10, best % 10);
        else
            bestLabel->setText("");
    }

    void process() override
    {
        if (input::pressed("again"))
            app::stage().changeScenes("play", "hud", Transition::fade(30));
    }
};
```

`changeScenes` loads a one-screen scene on each screen in one fade. Add the action `again` on Start and
A, and press F5.

![The end scene after all five lanterns](images/end.png)

That's the whole game, and `tutorials/lantern_courtyard` has the finished version to compare with.
Played through in melonDS, it keeps 60 frames a second: the 3D engine draws at most 1460 polygons a
frame, and the processor is busy for about 10 ms of each frame's 16.7.

## Where next

- The wisp only patrols. [Enemies that find their way](../guides/navigation.md) makes it chase the
  lamplighter round the well and the walls.
- [3D art that looks good on a DS](../guides/baked-3d-art.md) explains how the courtyard, its baked
  light and the lamplighter were made, with the Blender scripts in the finished game's `models/`.
- [Conversations](../guides/conversations.md) and [Monsters, items and flags](../guides/game-data.md)
  give the lamplighter someone in the courtyard to talk to, a task from them, and the progress kept
  in the save.

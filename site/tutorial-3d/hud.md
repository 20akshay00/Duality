# The flare and the end

The bottom screen is still empty, and the player has no defence against the wisp. We'll put the count, the time and
a button there. A tap on the button makes the lamplighter flare its lantern on the other screen, which drives the
wisp back. Then the game gets an end and a best time.

## A second scene for the bottom screen

1. Make a new scene, click 2D scene, and name the root `Hud`.
2. In the canvas toolbar, click the button that says Both screens and choose Bottom screen. A scene for one screen
   has its own world, which starts at (0, 0) on either screen.
3. In the same menu, choose This scene's own plan. The project's plan is for the 3D screen, and this one shows a
   picture and text. Set BG0 to Debug (duality's own debug text), BG1 to Labels, BG2 to Off, and BG3 to an Image
   layer named `Back`.
4. Add these nodes under `Hud`:

| Node | Type | Properties |
|---|---|---|
| `Night` | {doc}`Background2D <../reference/background2d>` | `texture` hud, `layer` Back |
| `Lanterns` | {doc}`Label <../reference/label>` | `position` (8, 6), `color` `#ffd060` |
| `Time` | Label | `position` (248, 6), `align` Right, `color` `#e0e8ff` |
| `Best` | Label | `text` "Best -", `position` (248, 22), `align` Right, `color` `#a0a8d0` |
| `Flare` | {doc}`TextureButton <../reference/texturebutton>` | `texture` flare_button, `position` (128, 92) |
| `Hint` | Label | `text` "Tap the lantern to flare", `position` (128, 128), `align` Center, `color` `#a0a8d0` |
| `Cooldown` | {doc}`Timer <../reference/timer>` | `waitTime` 4, `oneShot` on |

5. Save the scene as `hud`.
6. Open Project > Project settings. On the General tab, the start scene is `play`, which takes one screen, so there
   is a second field below it, Other screen. Choose `hud`.

A TextureButton is a button drawn from a picture. `flare_button.png` holds four 64x64 frames side by side, for
the button at rest, pressed, focused and disabled.

Press F5, and both scenes start, the courtyard above and the empty counts below.

## The flare

The lamplighter comes first. When it flares, it raises its lantern, sparks fly and a sound plays. In `lamplighter.h`,
add `#include "duality/audio/audio.h"` and `#include "duality/nodes/3d/particles3d.h"`, and a field after `player`:

```{code-block} cpp
:caption: source/lamplighter.h, after player

    /// The burst of sparks from the lantern on a flare.
    NodeRef<Particles3D> sparks;
```

Add the function after `process()`:

```{code-block} cpp
:caption: source/lamplighter.h, after process()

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

`animate()` would go straight back to walking or standing, so it has to wait until the flare has played. Add
`bool flaring_ = false;` beside `moving_`, and this in `animate()`, after its first `if`:

```{code-block} cpp
:caption: source/lamplighter.h, in animate()

        if (flaring_ && std::strcmp(player->currentAnimation(), "Flare") == 0 && player->isPlaying())
            return; // the flare plays to its end
        flaring_ = false;
```

`Flare` plays once and stops, because `models/lamplighter.import.json` lists it under `playOnce`.

For the sparks, add a Particles3D called `Sparks` next to `Glow`, under the `Lamp` bone. Put it at (0, 0.13, 0), with
the `effect` `flare`, `oneShot` on and `emitting` off, and set the lamplighter's `sparks` to it.

Now the wisp. A flare pushes it 3 metres back along its path, and for two seconds it can't hurt anyone. In `wisp.h`,
add `#include "duality/nodes/tree/tween.h"` and two fields after `speed`:

```{code-block} cpp
:caption: source/wisp.h, after speed

    /// How far back along the path a flare pushes it, in metres.
    /// @range 0 10 0.25
    fx12 pushBack = 3;
    /// How long it stays harmless after a flare, in frames (60 a second).
    int scaredFrames = 120;
```

The wisp now stands still while it's scared, so `process()` changes, and the flare goes after it:

```{code-block} cpp
:caption: source/wisp.h, in place of process()

    void process() override
    {
        if (!scared_)
            progress += speed;
    }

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

And a scared wisp catches nobody:

```{code-block} cpp
:caption: source/wisp.h, in place of the private: part

private:
    void onTouch(PhysicsBody3D &)
    {
        if (!scared_)
            caughtPlayer.emit();
    }

    void calm() { scared_ = false; }

    bool scared_ = false;
```

One tween does the whole flare. Its steps run one after the other: pull `progress` back over 30 frames, wait for the
rest of the two seconds, then call `calm`.

## The end and the best time

The game remembers the fastest time to light all five lanterns. As in Falling Catch, that takes a small struct and a
file for what outlives a scene. Make `source/best_time.h`:

```{code-block} cpp
:caption: source/best_time.h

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

The courtyard has more to do now. It counts the frames, passes a flare on to the lamplighter and the wisp, and ends
the game either way. This is its whole script:

```{code-block} cpp
:caption: source/courtyard.h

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

`flare()` reaches the wisp only when it's within 3 metres, so a flare from across the courtyard is wasted.

`end()` stores the time if it's a new best and changes to a scene called `end`. That scene, which we'll make below,
covers both screens, so it replaces the courtyard and the bottom screen's scene together.
`app::stage()` is what holds the scenes on the two screens, and it makes such a change.

## Reaching the other screen

The button is in one scene and the lamplighter in another, so the button's scene has to find the courtyard. In
Project settings, on the Input map tab, add the action `flare` on A, for players who'd rather not tap. Then attach a
script to `Hud`, keep the class name, and fill it in:

```{code-block} cpp
:caption: source/hud.h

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

The way across is in `courtyard()`. Each screen runs its own tree of nodes, and `app::stage().tree(Screen::Top)`
is the one on the top screen. Its root is our `Courtyard`, and `as<Courtyard>()` checks that it really is one.
On the end screen it won't be, and then the function gives `nullptr`. The script asks again every frame and
doesn't keep the answer, because the courtyard is removed and made anew for each game.

`flareButton->press()` does what a tap does, so A and the stylus end up in the same function. A disabled button can't
be pressed, and that's how the timer enforces the four seconds between flares.

1. Save the file, and set `Hud`'s five fields: `lanternsLabel` to `Lanterns`, `timeLabel` to `Time`, `bestLabel` to
   `Best`, `flareButton` to `Flare`, and `cooldown` to `Cooldown`.
2. Connect `Flare`'s signal `pressed` to `onFlarePressed` on `Hud`.
3. Connect `Cooldown`'s signal `timeout` to `onCooledDown`.

Press F5 and wait for the wisp. Tap the button, or press A, when it comes near, and it's thrown back along its path.
Don't finish the game yet, because the end scene is still missing.

## The end scene

1. Make a new scene, click 2D scene, and name the root `End`. It covers both screens, which is the default.
2. Give it a plan of its own, the same as the `hud` scene's.
3. Add two Background2Ds with the `texture` `hud` and the `layer` Back: `NightTop`, and `NightBottom` at (0, 256) with
   its `screens` set to Bottom.
4. Add four Labels with `align` Center:

| Name | `text` | `position` | `color` |
|---|---|---|---|
| `Title` | | (128, 76) | `#ffd060` |
| `Time` | | (128, 100) | `#e0e8ff` |
| `Best` | | (128, 116) | `#a0a8d0` |
| `Again` | Press START to play again | (128, 340) | `#e0e8ff` |

5. Save the scene as `end`.

This scene has no 3D, but it does show a full picture on the top screen, and `3DBigTextures` leaves too little
memory for one. So it needs a VRAM recipe of its own. The editor has no field for that yet. Open
`scenes/end.scene.json` in your code editor and add one line after the first `{`:

```{code-block} json
:caption: scenes/end.scene.json

  "vramRecipe": "2D",
```

duality switches to that recipe while the screens are dark, and back again when the courtyard returns.

Attach a script to `End` with the class name `EndScreen`, and fill it in:

```{code-block} cpp
:caption: source/end_screen.h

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

`changeScenes` puts a scene on each screen in one fade. The time was counted in frames, which is exact, and only
becomes seconds here, where it's shown.

1. Save the file, and set `titleLabel`, `timeLabel` and `bestLabel` to the labels `Title`, `Time` and `Best`.
2. Add the action `again` on Start and A in the Input map.
3. Press F5 and light all five.

![The end scene after all five lanterns](images/end.png){.ds-screens}

That's the whole game, and `tutorials/lantern_courtyard` has the finished version to compare with.
In melonDS, an emulator, it keeps 60 frames a second. It draws at most 1460 polygons a frame, and the processor is
busy for about 10 ms of each frame's 16.7.

## Where next

- The wisp only patrols. [Enemies that find their way](../guides/navigation.md) makes it chase the
  lamplighter round the well and the walls.
- [3D art that looks good on a DS](../guides/baked-3d-art.md) explains how the courtyard, its baked
  light and the lamplighter were made, with the Blender scripts in the finished game's `models/`.
- [Conversations](../guides/conversations.md) and [Monsters, items and flags](../guides/game-data.md)
  give the lamplighter someone in the courtyard to talk to, a task from them, and the progress kept
  in the save.

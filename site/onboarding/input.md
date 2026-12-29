# Input and saves

*Example project: `examples/course/11-input-save`. [Try it](#try-it), at the end, says what to do with it.*

A player types a name, presses Start, shuts the lid and drops the DS in a bag. Tomorrow the name should
still be there. On a PC the operating system would take care of nearly all of that. It tells the game which
keys were pressed, writes its files, and puts the machine to sleep.

A DS game has no operating system under it. It reads the buttons and the touch screen itself, once a frame,
it decides when to sleep, and where its save ends up depends on whether it runs on a DSi, from a flashcart
or in an emulator. duality hides most of that, and this chapter is about what it hides and the few places
where it can't.

## Buttons, the stylus and the lid

The DS has 12 buttons (the four directions of the + pad, A, B, X, Y, L, R, Start and Select), a touch
screen and a lid that the game can see. Remember from chapter 1 that some of this hardware is wired
only to the {term}`ARM7`. The ARM9 can read ten of the buttons itself, but X, Y, the touch screen
and the lid reach it only through the ARM7, which reads them and passes them on. duality reads
everything once, as the first stage of each frame, so every node's `process()` in that frame sees
the same state.

The touch screen covers the bottom screen only. The top screen has no touch panel at all, which is
why the stylus always belongs to whichever scene is on the bottom (chapter 2 had it change hands
when the screens swapped). The panel reports one point at a time, and not as a pixel. It gives two
12-bit numbers that depend on where the pressure is, and libnds turns them into a pixel with the
{term}`calibration` stored in the console's firmware. That calibration comes from the player, who
tapped two crosses in System Settings, and the firmware kept each tap's reading beside the pixel the
cross was on.

So the conversion is only as good as those two taps. If the player tapped a little to the right of both
crosses, every later reading comes out that much too far left, and a tap near the edge of a button presses
its neighbour. Your game can't fix this, because it receives only the pixel, and the player's
calibration is the console's setting for every game. What it can do is leave room. A button the
size of the stylus tip invites near misses on a badly calibrated DS, so make buttons well larger
than that, with a gap between neighbours, and keep a destructive button (erase, quit) away from a
common one.

In duality, `input::touch()` gives the stylus in bottom-screen pixels, x from 0 to 255 and y from 0
to 191, with `held`, `pressed` on the frame it touched down and `released` on the frame it lifted.
`startX` and `startY` keep where the touch began and `dragX()` and `dragY()` say how far it has
moved since. `input::gestures()` goes a step further and says what the touch was: a tap, a double tap, a
long press, a drag, or a flick with its speed. A Button or a Keyboard handles taps for you, so
you read the touch yourself only for things like drawing or dragging.

The lid is an input too. When the player closes it, the console should
go to sleep, and duality owns that. On the frame the lid closes, every node's `onLidClosed()` runs and
the frame finishes; only then does the console sleep, between frames. A save started in `onLidClosed()`
is complete before the power drops to sleep, and when the lid opens every node gets `onLidOpened()`.
`input::lidJustClosed()` and `lidJustOpened()` tell `process()` about it too, and
`os::setSleepOnLid(false)` keeps the console awake with the lid shut, for music players. (Sleep on a
real DSi hasn't been checked yet.) In the PC host, F3 is the lid.

A DSi's power button gets the same treatment. In a game built for the DSi, every node's `onPowerButton()`
runs before the console leaves the game, so there's a last chance to save. A DS has a switch that cuts the
power at once, and no game hears about it. In the PC host, F8 is the power button.

That covers the hardware. The next question is how game code should ask about buttons.

## Actions instead of buttons

You've already met `input.json` in chapter 9, where `{ "blow": ["Mic", "X"] }` made blowing into
the microphone hold an action. An action is a name for a set of buttons. Game code asks
`input::pressed("jump")` rather than for button A, so the buttons can change without the code
changing.

```{code-block} json
:caption: input.json

{ "jump": ["A", "Up"], "pause": ["Start"] }
```

`input::held` is true while any of an action's buttons is down, `input::pressed` only on the frame the first
goes down, and `input::released` on the frame the last comes up. Six are built in and used by the GUI: `ui_accept` (A and Start),
`ui_cancel` (B), and `ui_up`, `ui_down`, `ui_left` and `ui_right` on the + pad. A game's
`input.json` can rebind those too. There's room for 32 actions, the built-in ones included.

The build turns `input.json` into a table compiled into the game, and it reports every mistake in
it with the file and the action. Asking for an action that doesn't exist, from code, stops the game
with the action's name, which catches a typo the first time that line runs. The names cost
nothing while the game runs, because each `"jump"` in your code becomes a number while it compiles.

`input::bind("jump", {input::Button::B})` changes an action while the game runs, for an options
screen or left-handed play. `input::buttons("jump")` reads the binding back as one 32-bit number, and
that number is what you'd save, so the player's choice survives a restart. Touch is the one thing
that isn't an action, because it's a position rather than a button.

## Typing

On a phone, text entry is the operating system's keyboard. A DS game draws its own, on the touch
screen, and duality's is a node, `Keyboard`, that you add to a scene on the bottom screen. It
types with the stylus or with the + pad and A, B deletes, L is Shift and Start (or the OK key)
emits `submitted`; a `Label` given as its `label` shows the text with a cursor as it's typed.

What the Keyboard costs is worth knowing, because it's built from the parts of earlier chapters. It
isn't 43 sprites, one per key. It's one picture on an image layer of the bottom screen, the BG2 or
BG3 of chapter 4, and the default one takes 240 of that screen's 1023 image tiles. Its three pages
(lower case, capitals, symbols) are three maps over the same tiles. The highlighted key is
a palette swap, from chapter 6: its cells point at a brighter copy of the keyboard's palette, so
moving the highlight rewrites a few map entries and no tiles. A background image on the same layer
can't be shown while the Keyboard is there, and other images on that screen share the tiles that
remain.

The picture is drawn when the Keyboard enters the tree, from its font and three colours, and that
took 9 ms in melonDS. That's about half a frame, once, so it's best done while a scene transition
covers the screen, which is when a new scene's Keyboard enters the tree anyway.

The name the player types is usually something to keep, and that brings us to saves.

## Keeping progress

A cartridge bought in a shop carries a save chip, and its size is part of the game's design:

| Chip | Sizes |
|---|---|
| EEPROM | 0.5, 8, 64 or 128 KB |
| FRAM | 8 or 32 KB |
| Flash | 256 KB to 8 MB |

A homebrew game doesn't have one. It runs from an SD card, the DSi's own or one in a
{term}`flashcart` on a DS, and it saves by writing an ordinary file on that card, through the
{term}`FAT` file system that BlocksDS provides. On a DSi in DSi mode the card is the console's own
slot. On a DS, the flashcart's {term}`DLDI` driver gives the game its card. melonDS can pretend to
be a flashcart with an SD card image, though that's off until you turn it on. The PC host uses a
folder. duality asks BlocksDS which of these it has, so your code never names one, and each game
gets its own folder on the card, `data/NAME/`, where NAME is the `name` in `project.json`.
Keeping the save away from the ROM's folder means a new version of the game, or a moved ROM, still
finds it.

In code, a save is a plain struct with default values, listed in a `DL_SAVE` line:

```{code-block} cpp
:caption: source/progress.h

struct Progress
{
    int best = 0;
    bool musicOn = true;
    char name[13] = "PLAYER";
    uint32_t jumpButtons = 0;   // input::buttons("jump")
};
DL_SAVE(Progress, best, musicOn, name, jumpButtons)

inline Progress progress;
```

```{code-block} cpp
:caption: source/game.h, in the functions that need them

save::load(progress);    // once, when the game starts
progress.best = score;
save::store(progress);   // at a quiet moment
```

It holds values, never pointers or nodes: numbers, `bool`s, `fx12`, `Vector2`, colours, enums,
fixed-size strings and arrays of integers. The limit is duality's, not the hardware's, and the
compiler checks it:

**At most 4 KB of save data per file.**

A struct of a few dozen fields takes a few hundred bytes, so this matters only for a game that saves
a whole level's state. A second slot is a second file, `save::store(progress, "slot2")`.

The struct isn't written as its bytes in memory. Each field goes into the file with its name (as a
number made from the name) and its type, so a later version of the game can load a save made by an
earlier one, even if the struct changed. Say version 1 saved
`int best`, and the player's best score is 4210. This is what version 2 loads:

| Version 2's struct | What the player gets |
|---|---|
| adds `int games = 0;` | `best` is 4210, `games` is 0 |
| removes `best` | the saved score is skipped, the rest loads |
| makes an array longer | the saved values, then the new ones at their default |
| changes `best` to `fx12` | `best` is back to 0 |
| renames `best` to `highScore` | `highScore` is 0 |

The first three are safe. In the last two the player loses the score without any error, so a field's name
and type are part of your game's file format once it has shipped. Renaming the struct itself makes
every old save unreadable, unless `DL_SAVE_AS` lists the old name.

## When saving fails or takes time

`save::store` blocks until the file is on the card, and writing to an SD card is slow next to a
frame. A 42-byte save took 2.5 ms in melonDS, and a real card is likely slower (not measured on a DSi
yet), so the frame it happens in comes out late. Store at quiet moments, like a game over, a menu, the end of a
level or the covered frame of a scene transition, and never every frame. Load once, when the game
starts, and read the struct after that, not the card.

A store can't leave a half-written save behind. duality writes the new save completely under another
name and only then swaps it for the old one, so if the power goes in the middle the next start loads
either the old save or the new one. A damaged file is caught by a checksum and loads as the
defaults.

The SD card can also be missing, most often in melonDS, which has no card until you give it one.
Then `save::available()` is false, every load and store returns `Unavailable`, and the game runs on
with its data in memory for the session. duality never stops the game over a save, because a full or
missing card is the player's situation rather than a bug in your game, so it's up to you to tell
them, the way Fruit Basket's title screen says "no SD card: scores aren't saved".

## What you can change

- Actions: `input.json` in the game's folder, or Project settings > Input map in the editor; at
  run time, `input::bind` and `input::buttons` (see the {doc}`Input page <../reference/input>`).
- The Keyboard's `font`, `keyColor`, `textColor`, `backColor`, `maxLength` (at most 46) and `layer`
  (see {doc}`Keyboard <../reference/keyboard>`).
- The stylus's gestures: `input::gestures()`, with their thresholds under `"gestures"` in `input.json`.
- The lid: `os::setSleepOnLid(false)`, and `onLidClosed()` / `onLidOpened()` in any node. On a DSi,
  `onPowerButton()`.
- Saves: the `DL_SAVE` struct (see {doc}`Save data <../reference/save-data>`), `save::load`, `store`, `available` and `erase`, slots by name. A bigger
  file: Project Settings > Engine limits > Save file size.
- In melonDS, an SD card for testing: Config > Emu settings > DLDI, enable it and pick an image file.
- In the PC host, `DUALITY_SAVE_DIR` picks the save folder, for a clean start.

## Try it

Open `examples/course/11-input-save` and run it in melonDS with an SD card image set up. Type a
name on the keyboard and press Start. The top screen shows the store's result and how long it took.
Press R to store again, then Select, which moves the `save` action from R to Y with `input::bind`;
now R does nothing and Y saves. Touch the bottom screen above the keyboard and drag, and watch the
pixel and the distance moved. Close the lid (F3 in the PC host) and open it again, and the count of
lid closes goes up, because `onLidClosed()` stored before the console slept.

Now restart the game. The name, the counts and the binding all come back, Y still saves, and the
top screen says the load returned `Loaded`. Turn melonDS's SD card off and run it again, and the game
still runs, saying that nothing is saved.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

That's the last chapter. From here, the {doc}`class reference <../reference/index>` has every node and
function, and `examples/fruit_basket` is a whole small game that uses most of what the course covered.

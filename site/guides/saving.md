# Saving the game

When the player switches the DS off, everything in its memory is gone. What should still be there tomorrow has to go
into a file on the SD card. In duality you make a list of those things, and one call writes them all.

[Falling Catch](../tutorial/game-over.md#saving-the-best-score) saves a single number this way. This guide does it for
a game with more to remember.

## What to keep

Make a struct (a plain group of values) with everything that a new session needs, and give each value the one that a
new game starts with. `DL_SAVE` after it names the ones to save:

```{code-block} cpp
:caption: source/progress.h

#pragma once

#include "duality/save/save.h"

struct Progress
{
    int level = 1;
    int hearts = 3;
    bool hardMode = false;
    char name[12] = "PLAYER";
};
DL_SAVE(Progress, level, hearts, hardMode, name)

inline Progress progress; // the game being played
```

`progress` is outside every node, so it lives on when the scene changes. Your scripts read and change it as the game
goes, and it's written to the card only when you say so.

It can hold whole numbers, `bool`, `fx12`, `Vector2`, `Color`, enums, text of a fixed length like `name`, and arrays of
whole numbers. It can't hold a node. Save what you'd need to put the node back, such as the number of the level and a
position. The items a player carries and the flags they've set have [types of their own](game-data.md), which go in
the struct as well. So do the tiles they've dug up: `ground->storeChanges(progress.mine)` fills a `MapChanges<256>` with
up to 256 changed cells of a map, and `restoreChanges()` puts them back.

## Loading and storing

One call reads the save into the struct:

```{code-block} cpp
:caption: source/title.h

save::load(progress);
```

Do this once, when the game starts or when the player chooses Continue. If there's no save yet, `progress` keeps the
values it has. For a new game, set it back with `progress = {};`.

Another call writes it, after you've changed what should be kept:

```{code-block} cpp
:caption: source/level.h

progress.level = 2;
save::store(progress);
```

The game stands still while the card is written. In a test on a DSi, writing 4 KB took 15 to 23 milliseconds,
about a frame, and other cards may be slower. So store when nobody will notice, such as at the end of a level, in a
menu, or as the screen fades, and never on every frame.

A DSi's power button gives you one more chance. Every node gets a call before the console turns off:

```{code-block} cpp
:caption: source/level.h

void onPowerButton() override { save::store(progress); }
```

A DS cuts the power at once, so don't rely on that call alone.

## Telling the player

A card can be full, locked or missing, and duality doesn't stop the game for it. `save::store` returns what happened,
and it's up to you to say so:

```{code-block} cpp
:caption: source/level.h

void saveGame()
{
    const save::Result result = save::store(progress);
    if (result == save::Result::Stored)
        message->setText("Saved");
    else if (result == save::Result::Unavailable)
        message->setText("No SD card: the game can't be saved");
    else
        message->setText("The SD card is full or locked");
}
```

If a store fails, or the power goes in the middle of one, the save from before is still there.

## More than one save

Both calls take the name of a **slot** as well. Each slot is a file of its own, and without a name it's `"save"`:

```{code-block} cpp
:caption: source/level.h

save::store(progress, "slot2");
```

`save::exists("slot2")` says whether there's a save in it, which is how a title screen knows to offer Continue.
`save::copy` and `save::erase` do what their names say. The editor has a view with three slots
[ready to copy](menus.md#save-slots):

![Three save slots, two of them with the miles sailed and one empty](media/menus-slots.png){.ds-screens}

Settings such as the volume belong in a struct and a slot of their own, so that they stay when the player erases a
game.

## When your game changes

Players will have saves from the first version of your game when you publish the second. Each value is saved under its
name, so most changes are safe:

| You | An old save |
|---|---|
| add a value | loads, and the new value has its default |
| remove one | loads, and the old value is ignored |
| change the order | loads |
| make an array or a text longer | loads, and the rest has its defaults |
| rename a value, or change its type | loads, but that value is back at its default |
| rename the struct | doesn't load |

Once your game is out, treat the names in the struct as fixed. If you have to rename the struct itself, use
`DL_SAVE_AS(NewName, "Progress", ...)` with its old name.

## Where the files are

On the SD card they're in `data/NAME/`, where NAME is the name in Project settings. The game finds them there even if
its own file is moved or replaced by a new version.

On the PC host they're in a folder of your user account (on Windows, `%APPDATA%\duality\NAME`). Delete the files to
play as a new player would, or set the environment variable `DUALITY_SAVE_DIR` to another folder.

melonDS has no SD card until you give it one, and then `save::store` returns `Unavailable`. In its settings, open the
DLDI tab, turn it on, and choose an image file for the card.

A save file holds up to 4096 bytes. If your struct needs more, the build tells you, and you can raise the limit in
Project settings, on the Engine limits tab.

The course explains [where a DS keeps a save](../onboarding/input.md#keeping-progress), and the internals page
{doc}`Game data and saves <../internals/game-data>` how the file is written so that it survives a power cut.

## Try it

In `examples/showcase`, run `run pc harbour`. Start a voyage, let it sail a few miles, press Start and quit to the
title. Close the game and run it again, and Continue is there with your miles.

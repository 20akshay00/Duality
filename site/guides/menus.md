# Title screens, pause menus and save slots

A game on a cartridge greets you with a title screen, stops when you press Start, and keeps more than one
save. Those menus are much the same from game to game, so duality has them ready-made, and the editor copies
them into your game. Choose Templates > Menus and pick a view. Its scene, script and art are copied, and the
scene opens.

The files are yours from then on. Redraw the art in `art/menus/`, move things about, or change the scripts. A
file your game already has is left alone, so adding a second view keeps your changes.

For a menu of your own, see [Menus and touch](menus-and-touch.md). All four views sit on the bottom screen, and the player can work them with the buttons alone or with the
stylus alone. Only opening the pause menu always takes a button.

![The title screen, with Continue, Start and Options](media/menus-title.png){.ds-screens}
![The pause menu over the game, with Resume, Options and Quit to title](media/menus-pause.png){.ds-screens}

## The title screen

Select the `TitleMenu` node and set its `gameScene` to your first level, and Start opens it. Continue shows up
only when there's a save. The menu can't know what is in your save, so it sends a
[signal](../getting-started/key-concepts.md#signals) when the player chooses, and a script of yours loads the
save. Here `title` is a `NodeRef<TitleMenu>`, and `progress` is your save struct (as in
[Falling Catch](../tutorial/game-over.md#saving-the-best-score)):

```{code-block} cpp
:caption: source/title.h

void ready() override
{
    title->startChosen.connect<&Title::onStart>(this);
    title->continueChosen.connect<&Title::onContinue>(this);
}
void onStart() { progress = {}; }
void onContinue() { save::load(progress); }
```

Both signals come before the scene changes, so the level starts with the right progress.

## The pause menu

1. Open the scene your game shows on the bottom screen, and drag `pause_menu` from the FileSystem panel onto
   its root in the Scene panel.
2. Set the new node's `titleScene` to your title screen, so Quit has somewhere to go.
3. Put the Labels that show the score, the lives and so on under one node, and set `hideWhilePaused` to it. The
   DS draws Labels in front of everything, the menu's window included, so they would show through.

Start opens the menu and stops the game on both screens. Start, B or Resume goes on. To open the menu with
another button, make an action for it (Project settings, on the Input map tab) and name it in `pauseAction`. If
your game saves on the way out, connect the signal `quitChosen` to a function that does.

## Options

![The options: music, effects, text speed and language](media/menus-options.png){.ds-screens}

The title screen and the pause menu both bring the options menu along: music and effects volumes, text
speed, and the language if your `strings.csv` has more than one. The volumes and the language take
effect as the player changes them. The text speed is for text that appears letter by letter, in a
{doc}`RichTextLabel <../reference/richtextlabel>`, and your script passes it on:

```{code-block} cpp
:caption: source/sign.h

line->revealSpeed = gameOptions.revealSpeed(); // before line->setText()
```

Options live in a save slot of their own, `settings`, so erasing a game leaves them. They load when a
scene with an options menu in it starts. If your game starts anywhere else, call `loadGameOptions()`
there. To show a language by its name instead of its code, add a `LANGUAGE_NAME` row to `strings.csv`,
with each column naming itself (`English`, `Français`).

## Save slots

![The save slots: two saves with their miles, and an empty slot](media/menus-slots.png){.ds-screens}

The save slots view has three slots to choose, copy and erase, and it asks before it copies or erases.
Your game writes the line that describes each save, in a function connected to the signal `slotShown`:

```{code-block} cpp
:caption: source/title.h

void onSlotShown(const char *slot, Label &line)
{
    Progress saved;
    save::load(saved, slot);
    line.format("World %d", saved.world);
}
```

Connect `slotChosen` to a function that loads the slot and opens the game. The player can choose an empty slot
too, for a new game. To put the slots behind the title screen, leave the title menu's `gameScene` empty and show
the slots when `startChosen` or `continueChosen` arrives.

## Try it

In `examples/showcase`, run `run pc harbour`. It opens a title screen with the save slots behind it, and choosing
a slot leads to a voyage where Start pauses. `source/harbour.h` is the script that joins the two views.

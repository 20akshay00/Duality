# Title screens, pause menus and save slots

Most games need the same four menus, so the editor can copy them into yours. Open the Templates menu,
then Menus, and pick a view. The editor copies its scene, script and art into your game and opens the
scene. The files are yours from then on. Redraw the art in `art/menus/`, move things about, or change
the scripts. A file your game already has is left alone, so adding a second view keeps your changes.

All four sit on the bottom screen, and the player can work them with the buttons alone or with the
stylus alone. Only opening the pause menu always takes a button.

## The title screen

Set `gameScene` on the `TitleMenu` node to your first level, and Start opens it. Continue shows up only
when there's a save. The menu can't know what is in your save, so load it when the menu tells you the
player chose Continue:

```cpp
void ready() override
{
    title->startChosen.connect<&Game::onStart>(this);
    title->continueChosen.connect<&Game::onContinue>(this);
}
void onStart() { progress = {}; }
void onContinue() { save::load(progress); }
```

Both signals come before the scene changes, so the level starts with the right progress.

## The pause menu

Instance `pause_menu` in a game scene on the bottom screen. Start opens it and stops the game on both
screens, and Start, B or Resume goes on. Set `titleScene` to give Quit somewhere to go, and save in
`quitChosen` if your game saves on the way out. To open the menu with another button, name an action of
`input.json` in `pauseAction`.

The DS draws your Labels in front of everything, the menu's window included. Put the Labels of your HUD
under one node and set `hideWhilePaused` to it, or they'll show through.

## Options

The title screen and the pause menu both bring the options menu along: music and effects volumes, text
speed, and the language if your `strings.csv` has more than one. The volumes and the language take
effect as the player changes them. Your own text has to read the text speed:

```cpp
line->revealSpeed = gameOptions.revealSpeed(); // a RichTextLabel, before setText()
```

Options live in a save slot of their own, `settings`, so erasing a game leaves them. They load when a
scene with an options menu in it starts. If your game starts anywhere else, call `loadGameOptions()`
there. To show a language by its name instead of its code, add a `LANGUAGE_NAME` row to `strings.csv`,
with each column naming itself (`English`, `Français`).

## Save slots

The save slots view has three slots to choose, copy and erase, and it asks before it copies or erases.
Your game writes the line that describes each save:

```cpp
void onSlotShown(const char *slot, Label &line)
{
    Progress saved;
    save::load(saved, slot);
    line.format("World %d", saved.world);
}
```

Connect that to `slotShown`, and `slotChosen` to a method that loads the slot and opens the game. An
empty slot can be chosen too, for a new game. To put the slots behind the title screen, leave
`gameScene` empty and show them in `startChosen` and `continueChosen`. The showcase's `harbour` scene
does this, and its `voyage` scene has the pause menu (both in `examples/showcase`).

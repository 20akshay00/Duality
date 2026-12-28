# Falling Catch

Over five short chapters we'll make a whole game. A cat walks along a shelf on the top screen and pushes the
crockery off. It falls past the hinge into the room on the bottom screen, where a mouse with a cushion on its
head catches it. You move the mouse with the D-pad or the stylus. Now and then the cat picks a cactus instead,
and catching three of those ends the game.
The best score is saved, so it's still there the next time you switch the DS on.

![The finished game in the PC host: the cat on its shelf on the top screen, the mouse and its cushion on the bottom one](images/playing.png){.ds-screens}

You need the editor running, and it helps to have made [Your first scene](../getting-started/index.md)
and read [Key concepts](../getting-started/key-concepts.md), which explains nodes, scenes, scripts, and signals
with this same game. The art and the sounds are ready-made. Each chapter ends with something you can play.

## The starter project

1. Copy the folder `tutorials/falling_catch_start` from the duality folder to wherever you keep your games.
2. In the editor, choose File > Open project and open the copy.

It has three things in it:

| File | What it is |
|---|---|
| `project.json` | the game's name (`falling_catch`, also the ROM's file name) and title |
| `art/` | the two screens' backgrounds (`shelf.png`, `room.png`), the cat, the mouse, the crockery, and the cactus |
| `sounds/` | a catch, a thud for the cactus, a smash, and a jingle for the end |

`crockery.png` holds a cup, a vase and a clock, each of them whole and in pieces. `art/crockery.import.json` tells
the build that these are six 32x32 frames side by side, so a sprite can show any one of them. The cat, the mouse
and the cactus have several frames too. The finished game is in `tutorials/falling_catch`, if you want to compare.

```{toctree}
:maxdepth: 1

one-world
falling
score
cat
game-over
```

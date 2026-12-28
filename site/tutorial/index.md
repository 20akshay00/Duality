# Falling Catch

Over four short chapters we'll make a whole game. A dragon guards its hoard on the top screen.
Treasure falls past the hinge into the mine on the bottom screen, where you catch it in a cart with the
D-pad or the stylus. Now and then a fireball falls instead, and catching three of those ends the game.
The best score is saved, so it's still there the next time you switch the DS on.

![The finished game in the PC host: the dragon on the top screen, the cart on the bottom one](images/playing.png){.ds-screens}

You need the editor running, and it helps to have made [Your first scene](../getting-started/index.md)
and read [Key concepts](../getting-started/key-concepts.md), which explains nodes, scenes, scripts, and signals
with this same game. The art and the sounds are ready-made. Each chapter ends with something you can play.

## The starter project

1. Copy the folder `tutorials/falling_catch_start` from the duality folder to wherever you keep your games.
2. In the editor, choose File > Open project and open the copy.

It has four things in it:

| File | What it is |
|---|---|
| `project.json` | the game's name (`falling_catch`, also the ROM's file name) and title |
| `art/` | the two screens' backgrounds (`top.png`, `bottom.png`), the mine cart, three kinds of treasure in one image, and a fireball |
| `fonts/` | Alagard, the storybook font of the score and messages |
| `sounds/` | a catch, a thud for the fireball and a jingle for the end |

`art/treasure.import.json` tells the build that `treasure.png` is three 32x32 frames side by side, so a
sprite can show any one of them. The finished game is in `tutorials/falling_catch`, if you want to compare.

```{toctree}
:maxdepth: 1

one-world
falling
score
game-over
```

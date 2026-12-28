# Toy Theatre

A knight with a paper bag for a helmet crosses the stage of a toy theatre, three screens wide. The top screen is the
stage. The bottom screen is backstage, with a wheel that raises a cardboard cloud and a rope that opens a castle gate.
You play the knight with the buttons and the stagehand with the stylus.

![The finished game: the knight rides a cloud on strings on the top screen, with the wheel that raises it below](images/playing.png){.ds-screens}

The first three chapters make a small platformer: a level drawn from tiles, a character who runs and jumps, and a
camera that follows. You can stop there if that's all you need. The fourth adds the backstage.

Make [Falling Catch](../tutorial/index.md) first, or at least its first two chapters. Adding nodes, attaching
scripts, input actions, and connecting signals work the same way here and aren't explained again.

## What you need

- [Tiled](https://www.mapeditor.org), a free editor for tile maps. duality reads the maps it saves.
- The starter project. Copy the folder `tutorials/toy_theatre_start` from the duality folder to wherever you keep your
  games, and open the copy with File > Open project.

| Folder | What it is |
|---|---|
| `art/` | the painted backdrop, the knight, the scenery, and the backstage |
| `maps/` | the tiles the stage is made of: a picture, `tiles.png`, and Tiled's file about it, `tiles.tsj` |
| `scenes/` | three ready-made pictures, of the cloud on its strings, the spotlight's beam, and the rope |

To draw your own pictures instead, see [Pictures for your game](../guides/art.md).

The finished game is in `tutorials/toy_theatre`. If you'd rather not draw the level yourself, copy `maps/stage.tmj` and
`maps/tiles.tsj` from there into your project's `maps` folder. That is the whole level, so the first chapters will
then have scenery in them that yours wouldn't yet.

```{toctree}
:maxdepth: 1

stage
actor
scrolling
backstage
```

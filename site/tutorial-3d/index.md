# Lantern Courtyard

The second tutorial is a small 3D game. A lamplighter walks round a courtyard on a floating island at
night, picking up the five lanterns left in it. A wisp drifts round the well in the middle, and if it
touches the lamplighter, the game is lost. A button on the bottom screen flares the lamplighter's own
lantern, which pushes the wisp back for a moment. The fastest time to light all five is saved.

![The courtyard on the top screen, the wisp beside the lamplighter, the flare button below](images/playing.png)

This one assumes you have made [Falling Catch](../tutorial/index.md). Scenes, scripts, signals, actions
and the save work the same way in 3D, so the chapters spend their time on what is new: a 3D scene and
its VRAM recipe, a character moving relative to a camera, areas and paths in 3D, and a separate scene
on each screen, which talk to each other.

## The starter project

Copy `tutorials/lantern_courtyard_start` from the duality folder and open the copy with File > Open
project. Everything in it is art:

| Folder | What it is |
|---|---|
| `models/` | the courtyard with its light baked in, grass tufts, the lamplighter with three animations, a lantern, and the night sky |
| `materials/` | how some of the models' surfaces are drawn: the sky without fog, the glowing panes, the lamplighter's texture |
| `effects/` | the particle effects: the wisp, the flare's sparks, the glow on the lamplighter's lantern, the sparks of a pickup, and drifting motes |
| `art/` | the bottom screen's background, the flare button and the particles' picture |
| `sounds/` | a pickup chime, the flare, the wisp's touch and a tune for the end |

The models were made by Blender scripts, which are in the finished game's `models/` folder beside them.
The guide [3D art that looks good on a DS](../guides/baked-3d-art.md) explains how. The finished game is
`tutorials/lantern_courtyard`.

```{toctree}
:maxdepth: 1

courtyard
walking
lanterns
hud
```

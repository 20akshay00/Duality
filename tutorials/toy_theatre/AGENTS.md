# Toy Theatre

The game that the scrolling-level tutorial (`site/tutorial-scrolling/index.md`) builds chapter by chapter. It is a finished
game to read and to change, inside the engine's repository. The repository's own notes are for changing the engine.
For this game follow `tools/new_game/game_agents.md`, where ENGINE is two folders up.

- `source/actor.h` runs and jumps; `source/crank.h` and `source/rope.h` are the controls on the bottom screen, and each
  sends a signal to a `source/scenery.h` on the top one; `source/spotlight.h` ends the play.
- The tutorial shows these scripts and scenes, so a change here needs the same change in its pages.
- `draw_art.py` draws the art and makes `maps/`. It also writes into `tutorials/toy_theatre_start`, the folder a reader
  begins from, where the two board tiles are left without a collision shape for the reader to add.
- A replay to begin with: `replays/whole_play.txt` plays from start to end.

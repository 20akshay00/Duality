# Falling Catch

The game that the 2D tutorial (`site/tutorial/index.md`) builds chapter by chapter. It is a finished game to read and to change, inside the engine's repository. The
repository's own notes are for changing the engine. For this game follow `tools/new_game/game_agents.md`, where
ENGINE is two folders up.

- `source/game.h` drops the treasure and the fireballs and keeps the score; `source/falling.h` is what falls,
  `source/cart.h` the player.
- The tutorial shows these scripts and scenes, so a change here needs the same change in its pages.
- `make_art.py` renders the art in Blender and `make_font.py` makes the font. Both also write into
  `tutorials/falling_catch_start`, the folder a reader begins from.
- A replay to begin with: `replays/sweep.txt` plays for a minute.

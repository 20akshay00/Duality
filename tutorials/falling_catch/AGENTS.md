# Falling Catch

The game that the 2D tutorial (`site/tutorial/index.md`) builds chapter by chapter. It is a finished game to read and to change, inside the engine's repository. The
repository's own notes are for changing the engine. For this game follow `tools/new_game/game_agents.md`, where
ENGINE is two folders up.

- `source/game.h` stocks the shelf, sends the cat and keeps the score; `source/cat.h` walks, stares and pushes;
  `source/falling.h` is what falls, `source/mouse.h` the player.
- The tutorial shows these scripts and scenes, so a change here needs the same change in its pages.
- `draw_art.py` draws the art and `make_smash.py` makes one of the sounds. Both also write into
  `tutorials/falling_catch_start`, the folder a reader begins from. New art keeps to the script's palette and
  its flat shapes, and green stays the cactus's own colour.
- A replay to begin with: `replays/sweep.txt` plays for a minute.

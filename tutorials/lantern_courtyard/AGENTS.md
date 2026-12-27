# Lantern Courtyard

The game that the 3D tutorial (`site/tutorial-3d/index.md`) builds chapter by chapter. It is a finished game to read and to change, inside the engine's repository. The
repository's own notes are for changing the engine. For this game follow `tools/new_game/game_agents.md`, where
ENGINE is two folders up.

- Two scenes run at once: `play` in 3D on the top screen and `hud` on the bottom one (`startSceneOther` in
  `project.json`). `source/courtyard.h` holds the rules, `source/lamplighter.h` the player and `source/wisp.h` the
  enemy.
- The tutorial shows these scripts and scenes, so a change here needs the same change in its pages.
- `make_art.py` and `make_sounds.py` make the 2D art and the sounds, and also write them into
  `tutorials/lantern_courtyard_start`, the folder a reader begins from. The Blender scripts in `models/` make the
  3D art; copy what changes there into the starter folder by hand.
- Replays to begin with: `replays/all_five.txt` wins the game, and `replays/caught.txt` loses it.

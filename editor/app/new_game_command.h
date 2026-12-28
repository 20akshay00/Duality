// `duality-editor --new-game FOLDER TITLE [--agent-notes]`: makes a game as the New game window does,
// from a terminal and without a window, for coding agents and scripts.

#pragma once

#include <string>
#include <vector>

// `args`: what follows --new-game, UTF-8. Prints the new game's folder, or why there is none, and
// returns the program's exit code. Like starting the editor, it records this editor's engine as the
// one that games' build.cmd use.
int runNewGameCommand(const std::vector<std::string> &args);

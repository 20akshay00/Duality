#pragma once

#include "duality/save/save.h"

/// What the game keeps between sessions: the best score so far.
struct HighScore
{
    int best = 0;
};
DL_SAVE(HighScore, best)

inline HighScore highScore; // loaded by the game as it starts, stored when it is beaten
inline int lastScore = 0;   // the score of the game that just ended, for the game-over scene

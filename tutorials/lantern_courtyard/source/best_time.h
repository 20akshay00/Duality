#pragma once

#include "duality/save/save.h"

/// What the game keeps between sessions: the fastest time to light all five lanterns.
struct BestTime
{
    int frames = 0; // 0: not done yet
};
DL_SAVE(BestTime, frames)

inline BestTime bestTime; // loaded as the courtyard starts, stored when it is beaten
inline bool lastWon = false; // how the last game ended, for the end scene
inline int lastFrames = 0;   // and how long it took

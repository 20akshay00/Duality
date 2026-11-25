// What Catcher keeps between sessions (save data, docs/save-data.html): loaded
// once by the title screen, stored at each game over.

#pragma once

#include "duality/save/save.h"

struct Progress
{
    int best = 0;  // the most fruit caught in one game
    int games = 0; // games played
};
DL_SAVE(Progress, best, games)

extern Progress progress; // defined in catcher.cpp

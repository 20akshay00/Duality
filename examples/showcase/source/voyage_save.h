// The voyage's progress, which the title (harbour.h) loads and the game (voyage.h) saves.

#pragma once

#include "duality/save/save.h"

struct VoyageSave
{
    int miles = 0;
};
DL_SAVE(VoyageSave, miles)

inline VoyageSave voyageSave;
inline char voyageSlot[33] = "voyage1"; // the slot the player chose

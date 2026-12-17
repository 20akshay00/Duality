// NavigationCost: this frame's path finding work, for the frame-time overlay (app.cpp). Each
// navigation region adds the ticks its queue took and the units of work it did; the app reads
// and clears it once a frame. Ticks are platform::ticks (converted only when shown).

#pragma once

#include <cstdint>

struct NavigationCost
{
    uint32_t ticks = 0;
    uint32_t units = 0;
};

inline NavigationCost navigationFrameCost;

// Observations from the fake platform layer used by the PC tests.

#pragma once

namespace host_platform {

struct Counters
{
    int uploads[2] = {0, 0}; // per screen
    int frees[2] = {0, 0};
    int liveTiles[2] = {0, 0}; // uploads - frees
};

Counters &counters();
void reset();

} // namespace host_platform

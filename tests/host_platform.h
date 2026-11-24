// Observations from the fake platform layer used by the PC tests.

#pragma once

namespace host_platform {

struct Counters
{
    int uploads[2] = {0, 0}; // per screen
    int frees[2] = {0, 0};
    int liveTiles[2] = {0, 0}; // uploads - frees
    int imageTiles[2] = {0, 0}; // image-layer tiles uploaded
    int imageFrees[2] = {0, 0}; // image-layer runs freed
};

Counters &counters();
void reset();

} // namespace host_platform

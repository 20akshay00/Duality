// Observations from the fake platform layer used by the PC tests.

#pragma once

#include <string>
#include <vector>

namespace host_platform {

struct Counters
{
    int uploads[2] = {0, 0}; // per screen
    int frees[2] = {0, 0};
    int liveTiles[2] = {0, 0}; // uploads - frees
    int imageTiles[2] = {0, 0}; // image-layer tiles uploaded
    int imageFrees[2] = {0, 0}; // image-layer runs freed
    // Audio calls, in order: "init", "effect 5 255 1024", "music 1 loop", "stop", "volume 512".
    std::vector<std::string> audio;
    // What the fake reports as playing (tests set these).
    bool musicPlaying = true, jinglePlaying = true;
};

Counters &counters();
void reset();

} // namespace host_platform

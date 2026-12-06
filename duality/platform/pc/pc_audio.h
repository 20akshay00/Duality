// The PC host's audio (audio.cpp) beyond the platform interface: what the rest of
// the PC host asks of it. PC only. (Effects it plays go to the resource monitor through
// pc_tool_hooks.h.)

#pragma once

namespace pc_audio {

// The simulated lid's sleep and F6's pause (platform.cpp): the DS's sound stops while it sleeps.
void setPaused(bool paused);

} // namespace pc_audio

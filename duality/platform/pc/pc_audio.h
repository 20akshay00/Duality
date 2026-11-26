// The PC host's audio (audio.cpp) beyond the platform interface: what the rest of
// the PC host asks of it. PC only.

#pragma once

#include "duality/platform/pc/monitor/effect_log.h"

namespace pc_audio {

// The simulated lid's sleep (platform.cpp): the DS's sound stops while it sleeps.
void setPaused(bool paused);

// Every effect asked for, with its length (the resource monitor's Audio panel).
const EffectLog &effectLog();

} // namespace pc_audio

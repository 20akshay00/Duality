// The platform interface: everything the engine needs from the hardware.
//
// Declared once here, implemented per platform (platform/nds/*.cpp now, a PC
// host later). The build compiles exactly one implementation, so these are
// plain function calls: no virtual dispatch.
//
// This grows in step 1c (DisplayState, tile uploads, palettes, screen layout).

#pragma once

#include "duality/core/input.h"

namespace platform {

void pollInput(input::RawInput &raw);

// How much of the current frame has elapsed, in percent. Meaningful below 100.
int frameTimePercent();

// Wait for the start of the next VBlank, then present.
// Until the renderer exists (step 1c), "present" means copying the RAM copies
// of OAM to the hardware.
void waitForVBlank();

} // namespace platform

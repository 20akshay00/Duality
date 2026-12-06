// The editor's platform layer (duality/platform/platform.h): the engine it links for
// its preview (preview_scene.h) draws into a DisplayEmulator, as the PC host's does,
// but there is no game window, no input, no sound and no save data.
//
// core::panic throws an EnginePanic instead of ending the program: a scene the
// engine can't load is a problem to show in the editor, not a reason to close it.

#pragma once

#include "duality/platform/pc/ds_display/display_emulator.h"

#include <cstdint>
#include <stdexcept>

struct EnginePanic : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

namespace preview_platform {

DisplayEmulator &display(); // where platform:: uploads go
// The shared sprite palette as last set (render::setPalette: procedural textures), 256 entries.
const uint16_t *sharedPalette();

} // namespace preview_platform

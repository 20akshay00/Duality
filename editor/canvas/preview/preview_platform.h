// The editor's platform layer (duality/platform/platform.h): the engine it links for
// its preview (preview_scene.h) draws into a DisplayEmulator, as the PC host's does,
// but there is no game window, no input, no sound and no save data. Its ROM files are only those
// the editor makes (setRomFiles): the strings table, for the canvas's language picker.
//
// core::panic throws an EnginePanic instead of ending the program: a scene the
// engine can't load is a problem to show in the editor, not a reason to close it.

#pragma once

#include "duality/platform/pc/ds_display/display_emulator.h"

#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

struct EnginePanic : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

namespace preview_platform {

DisplayEmulator &display(); // where platform:: uploads go
// The shared sprite palette as last set (render::setPalette: procedural textures), 256 entries.
const uint16_t *sharedPalette();
// The ROM's files the preview's engine can open (platform::openRomFile), by path ("strings/fr.bin");
// none at first. Closes any file open.
void setRomFiles(std::map<std::string, std::vector<uint8_t>> files);

} // namespace preview_platform

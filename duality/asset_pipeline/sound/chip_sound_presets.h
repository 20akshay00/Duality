// Made-up chip sounds (audio/chip_sound.h) of a kind, as sfxr and its descendants make them:
// each kind picks its parameters at random within ranges that sound like it (a pickup: a short
// high blip with a jump up; an explosion: noise with a punch and a long decay). The editor's
// chip sound panel starts from these, then the person adjusts. PC only.

#pragma once

#include "duality/asset_pipeline/sound/chip_sound_file.h"

#include <cstdint>

enum class ChipPreset : uint8_t
{
    Pickup,
    Laser,
    Explosion,
    PowerUp,
    Hit,
    Jump,
    Blip,
    Random, // anything within the parameters' ranges (still audible)
};
constexpr int CHIP_PRESET_COUNT = 8;
const char *chipPresetName(ChipPreset preset); // "Pickup", "Laser", ...

// The same seed gives the same sound.
ChipSoundSettings chipPreset(ChipPreset preset, uint32_t seed);
// `s` with some of its numbers moved a little (a variation on it).
ChipSoundSettings mutateChipSound(const ChipSoundSettings &s, uint32_t seed);

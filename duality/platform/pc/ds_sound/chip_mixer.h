// ChipMixer: the DS's tone and noise channels (8 to 15; psg_channel.h) mixed into the PC host's output.
//
// Headless Maxmod mixes a full-scale sample at full volume, centred, to about 16 of the 8-bit output's
// 127 (its mixer divides by 256 x 256 x 4); a chip channel at full volume (0x7FFF) is a full-scale
// sample, so centred it is divided by 2048.

#pragma once

#include "duality/platform/pc/ds_sound/psg_channel.h"

#include <cstdint>

class ChipMixer
{
public:
    // As platform::startChipChannel and setChipChannel: volume 0-127, pan 0-127 (64 the centre).
    void start(int channel, bool noise, int rate, int volume, int pan, int duty);
    void set(int channel, int rate, int volume, int pan, int duty);
    void stop(int channel) { channels_[channel].stop(); }

    // Adds `frames` frames (left, right) at `outputRate` Hz to `out`.
    void mix(int8_t *out, int frames, int outputRate);

private:
    PsgChannel channels_[16];
    int pans_[16] = {}; // stereo_mix's, 0-256
};

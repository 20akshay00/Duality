// StereoMix: adding one mono sample to the PC host's mix (signed 8-bit stereo) at a channel's pan, as
// the DS's mixer does (GBATEK, "DS Sound"): the left speaker gets (128 - pan) / 128 of it and the right
// pan / 128, so a centred sound is at half its level in each and a panned one at all of it in one.

#pragma once

#include <cstdint>

namespace stereo_mix {

constexpr int CENTRE = 128; // pan 0 (left) to 256 (right)

inline int8_t added(int8_t to, int value)
{
    const int mixed = to + value;
    return int8_t(mixed < -128 ? -128 : mixed > 127 ? 127 : mixed);
}

// The shares of a sample for the left (`side` 0) and right (1) speakers: 128 each at the centre, 0 to 256.
constexpr int share(int side, int pan) { return side == 0 ? 256 - pan : pan; }

// Maxmod's and the hardware's highest pan values (255, 127) mean fully right: 256.
constexpr int fromMaxmod(int pan) { return pan >= 255 ? 256 : pan; }
constexpr int fromHardware(int pan) { return pan >= 127 ? 256 : pan * 2; }

} // namespace stereo_mix

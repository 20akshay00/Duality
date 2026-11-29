// PsgChannel: one of the DS's tone or noise channels, emulated (GBATEK, "DS Sound"), for the
// PC host's mixer and the editor's preview of chip sounds (audio/chip_sound.h). Not used on
// the DS, where the hardware does this.
//
//   square  8 steps a period; high (+0x7FFF) for duty + 1 of them, low (-0x7FFF) for the rest
//   noise   a 15-bit shift register, from 0x7FFF; each step shifts it right, and a 1 shifted
//           out flips bits 13-14 (x ^= 0x6000) and gives -0x7FFF, a 0 gives +0x7FFF
//
// The channel takes `rate` steps a second (audio/chip_voice.h); next() gives one output
// sample at the mixer's rate (the step it's on: no filtering, as the DS).

#pragma once

#include "duality/audio/chip_sound.h"

#include <cstdint>

class PsgChannel
{
public:
    // Starts the wave from its first step (noise: the register reset).
    void start(ChipWave wave, int rate, int volume, int duty);
    // A playing channel's new values (as the DS's soundSetFreq / Volume / WaveDuty).
    void set(int rate, int volume, int duty);
    void stop() { active_ = false; }
    bool active() const { return active_; }

    // The next output sample at `outputRate` Hz: -0x7FFF..0x7FFF scaled by volume / 127
    // (0 when stopped).
    int next(int outputRate);

private:
    ChipWave wave_ = ChipWave::Square;
    bool active_ = false;
    int rate_ = 0, volume_ = 0, duty_ = 3;
    uint32_t fraction_ = 0; // progress to the next step, in rate units of outputRate
    int step_ = 0;          // square: 0-7
    uint16_t noise_ = 0x7FFF;
    bool noiseHigh_ = false;
};

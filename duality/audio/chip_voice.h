// ChipVoice: one chip sound playing (audio/chip_sound.h), stepped once a frame into what its
// hardware channel should do this frame: rate, volume and duty. Integer maths only, so the DS,
// the PC host, the editor's preview and the tests produce the same values.
//
//     ChipVoice v;
//     v.start(sound, 1, 1);             // volume and pitch multipliers (fx12)
//     while (const ChipVoice::Frame f = v.step(); f.playing)
//         ...                           // set the channel: f.rate, f.volume, f.duty

#pragma once

#include "duality/audio/chip_sound.h"
#include "duality/core/math/scalar/fixed.h"

#include <cstdint>

// A channel's rate: steps a second (a square wave has 8 steps a period, so a tone of f Hz is
// rate 8f; noise takes one step of its shift register per step). The DS's channel timers take
// 256 to 65535 here: tones of 32 to 8191 Hz.
constexpr int CHIP_MIN_RATE = 256;
constexpr int CHIP_MAX_RATE = 65535;

// The rate for a pitch (16.16 semitones above MIDI note 0): 69 << 16 -> 3520 (440 Hz x 8).
// Below CHIP_MIN_RATE: 0 (too low to play); above CHIP_MAX_RATE: CHIP_MAX_RATE.
int chipRate(int32_t pitch);

class ChipVoice
{
public:
    struct Frame
    {
        bool playing = false; // false: the sound has ended (stop the channel)
        int rate = 0;         // CHIP_MIN_RATE..CHIP_MAX_RATE
        int volume = 0;       // 0-127, the hardware's
        int duty = 3;         // the hardware's: 0-6, high for duty + 1 steps of 8 (square only)
    };

    // `volume` and `pitch` scale the sound's own (1: as made; pitch 2: an octave up).
    void start(const ChipSound &sound, fx12 volume, fx12 pitch);
    void setVolume(fx12 volume) { volume_ = volume; } // from the next step()
    // This frame's values, then on to the next frame.
    Frame step();
    bool playing() const { return sound_ != nullptr; }
    void stop() { sound_ = nullptr; }

private:
    void restart(); // the start, and each repeat: pitch, slide, duty, arpeggio

    const ChipSound *sound_ = nullptr;
    fx12 volume_ = 1, pitch_ = 1;
    int frame_ = 0;       // since the start (the envelope)
    int sinceRepeat_ = 0; // since the start or the last repeat
    int32_t note_ = 0;    // the pitch now, 16.16 semitones
    int32_t slide_ = 0;
    int32_t duty_ = 0;    // 8.8 eighths
    uint16_t vibrato_ = 0; // the vibrato's phase, 1/32768 turn
};

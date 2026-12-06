// A chip sound: a sound effect made by the DS's own tone and noise generators from a few
// numbers, not a recording (docs/learning/sound.html, "Chip sounds"). A file sounds/NAME.sfx.json
// (duality/asset_pipeline/sound/chip_sound_file.h: wave, pitch, slide, envelope ... in seconds, Hz and
// semitones), compiled by the build into this struct: the same values per frame (60 a second),
// in fixed point, so that the DS and the PC step them identically (audio/chip_voice.h).
//
// The hardware: channels 8-13 can play a square wave of 8 steps a period, high for 1 to 7 of
// them (the duty); channels 14-15 play noise (a 15-bit shift register: hiss, crashes). No
// samples: a chip sound costs no RAM beyond this struct. The engine changes pitch, volume and
// duty once a frame, as NES and Game Boy games did.

#pragma once

#include <cstdint>

enum class ChipWave : uint8_t
{
    Square, // channels 8-13
    Noise,  // channels 14-15
};

// Pitch is in semitones above MIDI note 0 (8.18 Hz), as 16.16 fixed point: 69 << 16 is A4, 440 Hz.
struct ChipSound
{
    ChipWave wave = ChipWave::Square;
    int32_t pitch = 69 << 16;    // at the start
    int32_t slide = 0;           // added to the pitch every frame (16.16 semitones)
    int32_t slideChange = 0;     // added to the slide every frame
    int32_t vibratoDepth = 0;    // 16.16 semitones either way
    uint16_t vibratoSpeed = 0;   // per frame, in 1/32768 of a turn
    uint16_t arpeggioFrame = 0;  // the frame of the jump (0: none)
    int32_t arpeggio = 0;        // the jump, 16.16 semitones
    uint16_t repeatFrames = 0;   // pitch, slide, duty and arpeggio start over this often (0: never)
    int16_t duty = 4 << 8;       // high steps of 8, as 8.8 fixed point: 1 << 8 to 7 << 8 (square only)
    int16_t dutySweep = 0;       // added to the duty every frame
    uint16_t attack = 0;         // frames rising from silence
    uint16_t sustain = 6;        // frames at full volume (falling from 1 + punch)
    uint16_t decay = 12;         // frames falling to silence
    uint16_t punch = 0;          // fx12: the sustain starts this much louder (4096: twice)
    uint16_t volume = 2048;      // fx12 (4096: the channel's full volume)
};

// How many frames a chip sound lasts: attack + sustain + decay, at least 1. (A slide below the
// lowest tone ends it sooner.)
constexpr int chipSoundFrames(const ChipSound &s)
{
    const int frames = s.attack + s.sustain + s.decay;
    return frames > 0 ? frames : 1;
}

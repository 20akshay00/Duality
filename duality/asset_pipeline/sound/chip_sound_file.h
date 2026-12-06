// A chip sound's file, sounds/NAME.sfx.json (docs/learning/sound.html, "Chip sounds"): the numbers a
// person edits, in seconds, Hz and semitones; compiled by the build into the per-frame
// ChipSound the engine plays (audio/chip_sound.h). PC only (the converter, the editor, tests).
//
//     { "wave": "square", "volume": 0.5, "frequency": 880, "slide": -40, "sustain": 0.05, "decay": 0.2 }
//
// wave          "square" (channels 8-13) or "noise" (14-15)
// volume        0-1 (1: the channel's full volume; loud)
// frequency     Hz at the start, 32-8000 (noise: how fast it changes; lower is a rumble)
// slide         semitones a second the pitch moves (up +, down -); slideChange: the slide's change a second
// vibratoDepth  semitones either way; vibratoSpeed: times a second
// arpeggio      semitones the pitch jumps, arpeggioTime seconds after the start (0: no jump)
// repeat        seconds after which pitch, slide, duty and arpeggio start over (0: never)
// duty          square only: eighths of each period high, 1-7 (4: a square; 1 or 7: thin);
//               dutySweep: eighths a second it changes
// attack        seconds rising from silence; sustain at full volume (starting `punch` louder,
//               0-1); decay falling to silence. Their sum is the sound's length.
//
// A missing key has its default; an unknown key or a value out of range is an error.

#pragma once

#include "duality/asset_pipeline/sound/sound_converter.h" // Pcm
#include "duality/audio/chip_sound.h"

#include <string>
#include <vector>

struct ChipSoundSettings
{
    ChipWave wave = ChipWave::Square;
    double volume = 0.5;
    double frequency = 440;
    double slide = 0, slideChange = 0;
    double vibratoDepth = 0, vibratoSpeed = 0;
    double arpeggio = 0, arpeggioTime = 0;
    double repeat = 0;
    double duty = 4, dutySweep = 0;
    double attack = 0, sustain = 0.1, punch = 0, decay = 0.2;
};

// The numeric keys, in the file's order: for the parser, the writer, the editor's sliders and
// the presets' mutations.
struct ChipSoundParameter
{
    const char *key;
    const char *label;
    double ChipSoundSettings::*value;
    double min, max;
    const char *unit;    // shown after the value ("Hz", "s", "semitones")
    const char *help;    // a tooltip
    bool squareOnly;     // duty, dutySweep
    bool whole;          // whole numbers only (duty)
};
const std::vector<ChipSoundParameter> &chipSoundParameters();

bool parseChipSound(const std::string &text, const std::string &path, ChipSoundSettings &out,
                    std::vector<std::string> &errors);
bool readChipSound(const std::string &path, ChipSoundSettings &out, std::vector<std::string> &errors);
std::string writeChipSound(const ChipSoundSettings &s); // every key, in order; ends with a newline

ChipSound compileChipSound(const ChipSoundSettings &s);

// What the DS plays (the engine's ChipVoice into an emulated channel), mono, -1..1 at full
// channel volume, at `rate` Hz (32768: the DS's output rate).
Pcm renderChipSound(const ChipSound &sound, int rate = 32768);

// "ui/select.sfx.json" and the like.
bool isChipSoundFile(const std::string &path);

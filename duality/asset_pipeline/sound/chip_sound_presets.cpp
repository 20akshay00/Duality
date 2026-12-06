#include "duality/asset_pipeline/sound/chip_sound_presets.h"

#include <algorithm>
#include <cmath>

namespace {

// xorshift32: small, and the same on every compiler (std's distributions aren't).
struct Dice
{
    uint32_t state;
    explicit Dice(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    double between(double lo, double hi) { return lo + (hi - lo) * double(next() >> 8) / double(1u << 24); }
    bool chance(double p) { return between(0, 1) < p; }
    int whole(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }
};

double round3(double v) { return std::round(v * 1000) / 1000; }

// Every value within its parameter's range, at 3 decimals (as the file keeps them).
ChipSoundSettings tidy(ChipSoundSettings s)
{
    for (const ChipSoundParameter &p : chipSoundParameters())
    {
        double &v = s.*(p.value);
        v = std::clamp(p.whole ? std::round(v) : round3(v), p.min, p.max);
    }
    if (s.attack + s.sustain + s.decay < 0.05)
        s.decay = 0.05;
    return s;
}

} // namespace

const char *chipPresetName(ChipPreset preset)
{
    static const char *const NAMES[CHIP_PRESET_COUNT] = {"Pickup", "Laser", "Explosion", "Power-up",
                                                         "Hit",    "Jump",  "Blip",      "Random"};
    return NAMES[int(preset)];
}

ChipSoundSettings chipPreset(ChipPreset preset, uint32_t seed)
{
    Dice d(seed);
    ChipSoundSettings s;
    s.volume = 0.5;
    switch (preset)
    {
    case ChipPreset::Pickup:
        s.frequency = d.between(700, 1800);
        s.duty = d.chance(0.5) ? 4 : 2;
        s.sustain = d.between(0.02, 0.08);
        s.punch = d.between(0.3, 0.6);
        s.decay = d.between(0.1, 0.3);
        if (d.chance(0.7))
        {
            s.arpeggio = d.chance(0.5) ? 12 : double(d.whole(3, 9));
            s.arpeggioTime = d.between(0.04, 0.09);
        }
        break;
    case ChipPreset::Laser:
        s.frequency = d.between(600, 2400);
        s.duty = d.whole(1, 4);
        s.slide = -d.between(40, 140);
        if (d.chance(0.3))
            s.slideChange = d.between(-100, 100);
        if (d.chance(0.5))
            s.dutySweep = d.between(-8, 8);
        s.sustain = d.between(0.04, 0.12);
        s.punch = d.chance(0.5) ? d.between(0, 0.4) : 0;
        s.decay = d.between(0.05, 0.2);
        break;
    case ChipPreset::Explosion:
        s.wave = ChipWave::Noise;
        s.frequency = d.between(40, 500);
        s.slide = d.chance(0.6) ? -d.between(0, 20) : 0;
        if (d.chance(0.25))
        {
            s.vibratoDepth = d.between(0.5, 3);
            s.vibratoSpeed = d.between(5, 20);
        }
        if (d.chance(0.3))
            s.repeat = d.between(0.15, 0.4);
        s.sustain = d.between(0.08, 0.3);
        s.punch = d.between(0.2, 0.8);
        s.decay = d.between(0.3, 0.9);
        break;
    case ChipPreset::PowerUp:
        s.frequency = d.between(200, 700);
        s.duty = d.chance(0.5) ? 4 : d.whole(1, 3);
        s.slide = d.between(10, 50);
        if (d.chance(0.5))
            s.repeat = d.between(0.06, 0.2);
        else if (d.chance(0.5))
        {
            s.vibratoDepth = d.between(0.2, 1);
            s.vibratoSpeed = d.between(8, 20);
        }
        s.sustain = d.between(0.2, 0.45);
        s.decay = d.between(0.1, 0.4);
        break;
    case ChipPreset::Hit:
        s.wave = d.chance(0.5) ? ChipWave::Noise : ChipWave::Square;
        s.frequency = s.wave == ChipWave::Noise ? d.between(200, 1500) : d.between(100, 600);
        s.duty = d.whole(1, 3);
        s.slide = -d.between(20, 90);
        s.sustain = d.between(0.02, 0.08);
        s.punch = d.between(0, 0.5);
        s.decay = d.between(0.05, 0.2);
        break;
    case ChipPreset::Jump:
        s.frequency = d.between(200, 500);
        s.duty = d.whole(2, 4);
        s.slide = d.between(20, 70);
        s.sustain = d.between(0.05, 0.15);
        s.decay = d.between(0.05, 0.2);
        break;
    case ChipPreset::Blip:
        s.frequency = d.between(400, 1600);
        s.duty = d.chance(0.5) ? 4 : 2;
        s.sustain = d.between(0.02, 0.07);
        s.decay = d.between(0.01, 0.06);
        break;
    case ChipPreset::Random:
        s.wave = d.chance(0.25) ? ChipWave::Noise : ChipWave::Square;
        for (const ChipSoundParameter &p : chipSoundParameters())
            s.*(p.value) = d.between(p.min, p.max);
        // Kept audible and short enough to judge: a moderate start, slides that don't vanish at once.
        s.volume = 0.5;
        s.frequency = std::exp(d.between(std::log(100.0), std::log(3000.0)));
        s.slide = d.chance(0.5) ? d.between(-60, 60) : 0;
        s.slideChange = d.chance(0.3) ? d.between(-60, 60) : 0;
        s.vibratoDepth = d.chance(0.3) ? d.between(0, 2) : 0;
        s.arpeggioTime = d.chance(0.3) ? d.between(0.02, 0.3) : 0;
        s.repeat = d.chance(0.2) ? d.between(0.05, 0.4) : 0;
        s.dutySweep = d.chance(0.3) ? d.between(-8, 8) : 0;
        s.attack = d.chance(0.3) ? d.between(0, 0.15) : 0;
        s.sustain = d.between(0.02, 0.4);
        s.decay = d.between(0.05, 0.6);
        break;
    }
    return tidy(s);
}

ChipSoundSettings mutateChipSound(const ChipSoundSettings &s, uint32_t seed)
{
    Dice d(seed);
    ChipSoundSettings out = s;
    for (const ChipSoundParameter &p : chipSoundParameters())
    {
        if (p.value == &ChipSoundSettings::volume || !d.chance(0.5))
            continue;
        double &v = out.*(p.value);
        if (p.value == &ChipSoundSettings::frequency) // by a ratio: up to about a minor third
            v *= std::exp2(d.between(-0.25, 0.25));
        else if (p.whole)
            v += d.whole(-1, 1);
        else
            v += (p.max - p.min) * d.between(-0.03, 0.03);
    }
    return tidy(out);
}

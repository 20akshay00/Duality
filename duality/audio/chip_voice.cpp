#include "duality/audio/chip_voice.h"

#include "duality/core/math/scalar/trig.h"

#include <algorithm>

namespace {

// 2^x for x in [0, 1], at compile time (exp(x ln 2) as a Taylor series).
consteval double pow2(double x)
{
    const double y = x * 0.69314718055994530942;
    double term = 1, sum = 1;
    for (int k = 1; k < 30; k++)
    {
        term *= y / k;
        sum += term;
    }
    return sum;
}

// The rate of each semitone of the lowest octave (MIDI notes 0-11: 8.18 Hz x 8 steps x 2^(k/12)),
// 16.16 fixed point; and 2^(i / (256 x 12)) for 1/256 of a semitone, 1.15 fixed point.
struct ChipRateTables
{
    uint32_t octave[12];
    uint16_t fraction[256];
};

consteval ChipRateTables makeChipRateTables()
{
    constexpr double NOTE0_HZ = 8.17579891564371; // 440 / 2^(69/12)
    ChipRateTables t{};
    for (int k = 0; k < 12; k++)
        t.octave[k] = uint32_t(NOTE0_HZ * 8 * pow2(k / 12.0) * 65536 + 0.5);
    for (int i = 0; i < 256; i++)
        t.fraction[i] = uint16_t(32768 * pow2(i / (256.0 * 12)) + 0.5);
    return t;
}

constexpr ChipRateTables RATES = makeChipRateTables(); // 560 bytes

constexpr int32_t NOTE_LIMIT = 256 << 16;         // the pitch is kept within +-256 semitones
constexpr int32_t DUTY_MIN = 1 << 8, DUTY_MAX = 7 << 8;

} // namespace

int chipRate(int32_t pitch)
{
    if (pitch < 0)
        return 0;
    const int note = pitch >> 16;
    const int octave = note / 12;
    if (octave > 12)
        return CHIP_MAX_RATE;
    const uint64_t r = (uint64_t(RATES.octave[note % 12]) * RATES.fraction[(pitch >> 8) & 0xFF]) >> 15;
    const uint64_t rate = ((r << octave) + 0x8000) >> 16;
    if (rate < uint64_t(CHIP_MIN_RATE))
        return 0;
    return rate > uint64_t(CHIP_MAX_RATE) ? CHIP_MAX_RATE : int(rate);
}

void ChipVoice::start(const ChipSound &sound, fx12 volume, fx12 pitch)
{
    sound_ = &sound;
    volume_ = volume;
    pitch_ = pitch;
    frame_ = 0;
    vibrato_ = 0;
    restart();
}

void ChipVoice::restart()
{
    sinceRepeat_ = 0;
    note_ = sound_->pitch;
    slide_ = sound_->slide;
    duty_ = sound_->duty;
}

ChipVoice::Frame ChipVoice::step()
{
    if (!sound_)
        return {};
    const ChipSound &s = *sound_;
    const int t = frame_;
    if (t >= chipSoundFrames(s))
    {
        sound_ = nullptr;
        return {};
    }

    // The envelope (fx12): attack 0 -> 1, sustain 1 + punch -> 1, decay 1 -> 0.
    int32_t envelope;
    if (t < s.attack)
        envelope = t * 4096 / s.attack;
    else if (t < s.attack + s.sustain)
        envelope = 4096 + int32_t(s.punch) * (s.attack + s.sustain - t) / s.sustain;
    else if (s.decay > 0)
        envelope = 4096 * (s.attack + s.sustain + s.decay - t) / s.decay;
    else
        envelope = 4096; // (no attack, sustain or decay: one frame at full volume)
    int64_t level = int64_t(s.volume) * envelope >> 12;  // fx12
    level = level * volume_.raw() >> 12;
    Frame f;
    f.playing = true;
    f.volume = std::clamp(int((level * 127 + 2048) >> 12), 0, 127);

    int64_t note = note_;
    if (s.vibratoDepth)
        note += int64_t(s.vibratoDepth) * sinFx(vibrato_).raw() >> 12;
    int rate = chipRate(int32_t(std::clamp<int64_t>(note, -NOTE_LIMIT, NOTE_LIMIT)));
    if (pitch_ != fx12(1))
        rate = int(std::min<int64_t>(int64_t(rate) * pitch_.raw() >> 12, CHIP_MAX_RATE));
    if (rate < CHIP_MIN_RATE) // slid below the lowest tone: the end
    {
        sound_ = nullptr;
        return {};
    }
    f.rate = rate;
    f.duty = std::clamp(int((duty_ + 128) >> 8), 1, 7) - 1; // (int(): int32_t is `long` on the DS)

    // On to the next frame.
    frame_++;
    sinceRepeat_++;
    slide_ = std::clamp(slide_ + s.slideChange, -NOTE_LIMIT, NOTE_LIMIT);
    note_ = std::clamp(note_ + slide_, -NOTE_LIMIT, NOTE_LIMIT);
    vibrato_ = uint16_t((vibrato_ + s.vibratoSpeed) & 0x7FFF);
    duty_ = std::clamp(duty_ + s.dutySweep, DUTY_MIN, DUTY_MAX);
    if (s.arpeggioFrame && sinceRepeat_ == s.arpeggioFrame)
        note_ = std::clamp(note_ + s.arpeggio, -NOTE_LIMIT, NOTE_LIMIT);
    if (s.repeatFrames && sinceRepeat_ >= s.repeatFrames)
        restart();
    return f;
}

// IMA-ADPCM: 4 bits a sample instead of 16 (docs/learning/streaming.html). Each sample is stored as
// the change from the previous one, in units of a step size that grows while the sound
// changes fast and shrinks while it changes slowly: the 4 bits pick the change (3 bits of
// size, 1 of sign) and the next step size. The decoder needs only the previous sample
// ("predictor") and the step's index, a few additions per sample.
//
// The DS's sound channels can play IMA-ADPCM themselves, but not as a stream (a ring buffer
// loops back to a point whose decoder state it can't know); recorded music is decoded here,
// on the ARM9, into a 16-bit stream (audio/music_stream.h). The converter encodes with the
// same state updates (duality/asset_pipeline/sound/stream_encoder.h), so the two agree bit for bit.

#pragma once

#include <cstdint>

namespace ima_adpcm {

// The decoder's state between samples.
struct State
{
    int32_t predictor = 0; // the last sample, -32768..32767
    int32_t index = 0;     // into STEPS, 0..88
};

inline constexpr int16_t STEPS[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

inline constexpr int8_t INDEX_CHANGE[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

// One sample from its 4 bits (the low 4 of `nibble`).
inline int16_t decode(State &s, unsigned nibble)
{
    const int32_t step = STEPS[s.index];
    int32_t diff = step >> 3;
    if (nibble & 1)
        diff += step >> 2;
    if (nibble & 2)
        diff += step >> 1;
    if (nibble & 4)
        diff += step;
    int32_t p = (nibble & 8) ? s.predictor - diff : s.predictor + diff;
    p = p < -32768 ? -32768 : p > 32767 ? 32767 : p;
    s.predictor = p;
    int32_t i = s.index + INDEX_CHANGE[nibble & 15];
    s.index = i < 0 ? 0 : i > 88 ? 88 : i;
    return int16_t(p);
}

// The 4 bits that come closest to `sample` from state `s`; leaves `s` as decode() would.
inline unsigned encode(State &s, int16_t sample)
{
    int32_t step = STEPS[s.index];
    int32_t diff = int32_t(sample) - s.predictor;
    unsigned nibble = 0;
    if (diff < 0)
    {
        nibble = 8;
        diff = -diff;
    }
    if (diff >= step)
    {
        nibble |= 4;
        diff -= step;
    }
    step >>= 1;
    if (diff >= step)
    {
        nibble |= 2;
        diff -= step;
    }
    step >>= 1;
    if (diff >= step)
        nibble |= 1;
    decode(s, nibble);
    return nibble;
}

} // namespace ima_adpcm

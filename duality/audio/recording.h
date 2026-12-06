// A recording from the microphone (docs/learning/sound.html, "The microphone"): 8-bit samples at
// platform::MIC_RATE (8192 a second), in a buffer the game owns, so RAM goes to recording only
// in a game that records, and only as much as it asks for:
//
//     inline RecordingBuffer<2 * MIC_SAMPLES_PER_SECOND> voice; // two seconds: 16 KB
//
//     audio::startRecording(voice);            // from now until full, or stopRecording()
//     if (!audio::recording()) ...             // full: it stopped by itself
//     audio::playRecording(voice, 1, 1.5_fx);  // an effect: half an octave and a bit up
//
// Starting again records over it. The microphone is on while it records (platform::setMicActive).

#pragma once

#include "duality/platform/platform.h"

#include <cstdint>

constexpr int MIC_SAMPLES_PER_SECOND = platform::MIC_RATE;

// Made only as a RecordingBuffer, which keeps the room playback needs before the samples.
class Recording
{
public:
    Recording(const Recording &) = delete;
    Recording &operator=(const Recording &) = delete;

    const int8_t *samples() const { return buffer_; }
    int capacity() const { return capacity_; }
    int length() const { return length_; } // samples recorded so far
    int frames() const { return int(int64_t(length_) * 60 / platform::MIC_RATE); } // at 60 a second

protected:
    Recording(int8_t *buffer, int capacity) : buffer_(buffer), capacity_(capacity) {}

private:
    friend struct RecordingAccess; // audio.cpp
    int8_t *buffer_;
    int capacity_;
    int length_ = 0;
};

// A Recording with its own buffer of `Samples` (whole words: a multiple of 4), and before it the
// header playback writes (platform::SAMPLES_HEADER_BYTES: on the DS, Maxmod's; 324 bytes).
template <int Samples>
class RecordingBuffer : public Recording
{
    static_assert(Samples > 0 && Samples % 4 == 0, "a recording's length is whole words: a multiple of 4 samples");

public:
    RecordingBuffer() : Recording(data_, Samples) {}

private:
    static_assert(platform::SAMPLES_HEADER_BYTES % 4 == 0, "the samples follow the header word-aligned");
    alignas(32) uint8_t header_[platform::SAMPLES_HEADER_BYTES]; // (32: whole cache lines for the DS's flush)
    int8_t data_[Samples];                                        // right after it: no padding between
};

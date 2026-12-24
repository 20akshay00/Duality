// SampleMixer: recordings played back on the PC host (platform::playSamples): 8-bit samples stepped at
// their rate x pitch (nearest sample), mixed at the level Maxmod gives an effect of that volume (sample x
// volume / 2048, its divisor, when centred). Four at a time; a fifth replaces the oldest.

#pragma once

#include <cstdint>

class SampleMixer
{
public:
    static constexpr int HANDLE_BIT = 1 << 29; // Maxmod's handles are 16-bit

    // As platform::playSamples (volume and pan 0-255), for a mix at `outputRate` Hz. Returns a handle.
    int play(const int8_t *samples, int count, int sampleRate, int volume, int pan, int rate, int outputRate);
    void setLevels(int handle, int volume, int pan); // nothing if it has ended
    void stop(int handle);

    // Adds `frames` frames (left, right) to `out`.
    void mix(int8_t *out, int frames);

private:
    struct Play
    {
        const int8_t *samples = nullptr;
        int count = 0;
        uint64_t position = 0, step = 0; // 32.32 fixed point, in samples
        int volume = 0;
        int pan = 0;    // stereo_mix's, 0-256
        int handle = 0; // 0: free
    };
    Play *find(int handle);

    Play plays_[4];
    int serial_ = 0;
};

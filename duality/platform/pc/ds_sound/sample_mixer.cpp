#include "duality/platform/pc/ds_sound/sample_mixer.h"

#include "duality/platform/pc/ds_sound/stereo_mix.h"

int SampleMixer::play(const int8_t *samples, int count, int sampleRate, int volume, int pan, int rate, int outputRate)
{
    serial_ = (serial_ + 1) & 0xFFFFF;
    const int slot = serial_ & 3; // the oldest of the four
    Play &p = plays_[slot];
    p.samples = samples;
    p.count = count;
    p.position = 0;
    p.step = (uint64_t(sampleRate) * uint64_t(rate) << 22) / uint64_t(outputRate); // (rate / 1024) << 32
    p.volume = volume;
    p.pan = stereo_mix::fromMaxmod(pan);
    p.handle = HANDLE_BIT | (serial_ << 2) | slot;
    return p.handle;
}

SampleMixer::Play *SampleMixer::find(int handle)
{
    Play &p = plays_[handle & 3];
    return p.handle == handle ? &p : nullptr;
}

void SampleMixer::setLevels(int handle, int volume, int pan)
{
    if (Play *p = find(handle))
    {
        p->volume = volume;
        p->pan = stereo_mix::fromMaxmod(pan);
    }
}

void SampleMixer::stop(int handle)
{
    if (Play *p = find(handle))
        p->handle = 0;
}

void SampleMixer::mix(int8_t *out, int frames)
{
    for (Play &p : plays_)
    {
        if (!p.handle)
            continue;
        for (int i = 0; i < frames; i++)
        {
            const uint64_t at = p.position >> 32;
            if (at >= uint64_t(p.count))
            {
                p.handle = 0;
                break;
            }
            const int value = p.samples[at] * p.volume;
            for (int side = 0; side < 2; side++)
                out[i * 2 + side] =
                    stereo_mix::added(out[i * 2 + side], value * stereo_mix::share(side, p.pan) / (128 * 2048));
            p.position += p.step;
        }
    }
}

#include "duality/platform/pc/ds_sound/chip_mixer.h"

#include "duality/platform/pc/ds_sound/stereo_mix.h"

void ChipMixer::start(int channel, bool noise, int rate, int volume, int pan, int duty)
{
    channels_[channel].start(noise, rate, volume, duty);
    pans_[channel] = stereo_mix::fromHardware(pan);
}

void ChipMixer::set(int channel, int rate, int volume, int pan, int duty)
{
    channels_[channel].set(rate, volume, duty);
    pans_[channel] = stereo_mix::fromHardware(pan);
}

void ChipMixer::mix(int8_t *out, int frames, int outputRate)
{
    bool any = false;
    for (const PsgChannel &c : channels_)
        any = any || c.active();
    if (!any)
        return;
    for (int i = 0; i < frames; i++)
    {
        int64_t sum[2] = {};
        for (int c = 8; c < 16; c++)
        {
            const int value = channels_[c].next(outputRate);
            for (int side = 0; side < 2; side++)
                sum[side] += value * stereo_mix::share(side, pans_[c]);
        }
        for (int side = 0; side < 2; side++) // (a share of 128 is the centre: / 128, then / 2048)
            out[i * 2 + side] = stereo_mix::added(out[i * 2 + side], int((sum[side] + (1 << 17)) >> 18));
    }
}

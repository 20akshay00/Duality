#include "duality/platform/pc/ds_sound/psg_channel.h"

void PsgChannel::start(bool noise, int rate, int volume, int duty)
{
    isNoise_ = noise;
    active_ = true;
    fraction_ = 0;
    step_ = 0;
    noise_ = 0x7FFF;
    noiseHigh_ = false; // (what the register before 0x7FFF gave: 0x3FFF shifts out a 1)
    set(rate, volume, duty);
}

void PsgChannel::set(int rate, int volume, int duty)
{
    rate_ = rate;
    volume_ = volume;
    duty_ = duty;
}

int PsgChannel::next(int outputRate)
{
    if (!active_ || outputRate <= 0)
        return 0;
    int high;
    if (!isNoise_)
        high = step_ <= duty_; // high for duty + 1 of the 8 steps
    else
        high = noiseHigh_;
    const int value = (high ? 0x7FFF : -0x7FFF) * volume_ / 127;

    // On by `rate` steps a second.
    fraction_ += uint32_t(rate_);
    while (fraction_ >= uint32_t(outputRate))
    {
        fraction_ -= uint32_t(outputRate);
        if (!isNoise_)
            step_ = (step_ + 1) & 7;
        else
        {
            const bool out = noise_ & 1;
            noise_ = uint16_t(noise_ >> 1);
            if (out)
                noise_ ^= 0x6000;
            noiseHigh_ = !out;
        }
    }
    return value;
}

#include "duality/audio/chip_channels.h"

#include "duality/platform/platform.h"

int ChipChannels::play(const ChipSound &sound, fx12 volume, fx12 pitch, int pan)
{
    // Slots 0-1 are the square channels, 2-3 the noise channels.
    const int first = sound.wave == ChipWave::Noise ? 2 : 0;
    int slot = -1;
    for (int i = first; i < first + 2 && slot < 0; i++)
        if (!slots_[i].handle)
            slot = i;
    if (slot < 0) // both busy: the older one
        slot = slots_[first].serial - slots_[first + 1].serial < 0x80000000u ? first + 1 : first;

    Slot &s = slots_[slot];
    s.voice.start(sound, volume, pitch);
    const ChipVoice::Frame f = s.voice.step();
    if (!f.playing) // (too low to play at all)
    {
        end(slot);
        return 0;
    }
    serial_++;
    s.serial = serial_;
    s.handle = HANDLE_BIT | int((serial_ & 0xFFFFFF) << 2) | slot;
    s.fresh = true;
    s.pan = pan;
    platform::startChipChannel(CHANNELS[slot], sound.wave == ChipWave::Noise, f.rate, f.volume, pan, f.duty);
    return s.handle;
}

void ChipChannels::setLevels(int handle, fx12 volume, int pan)
{
    if (!playing(handle))
        return;
    Slot &s = slots_[handle & 3];
    s.voice.setVolume(volume);
    s.pan = pan;
}

void ChipChannels::end(int slot)
{
    Slot &s = slots_[slot];
    if (s.handle)
        platform::stopChipChannel(CHANNELS[slot]);
    s.voice.stop();
    s.handle = 0;
    s.fresh = false;
}

void ChipChannels::stop(int handle)
{
    const int slot = handle & 3;
    if ((handle & HANDLE_BIT) && slots_[slot].handle == handle)
        end(slot);
}

bool ChipChannels::playing(int handle) const
{
    return (handle & HANDLE_BIT) && slots_[handle & 3].handle == handle;
}

void ChipChannels::update()
{
    for (int i = 0; i < COUNT; i++)
    {
        Slot &s = slots_[i];
        if (!s.handle)
            continue;
        if (s.fresh)
        {
            s.fresh = false;
            continue;
        }
        const ChipVoice::Frame f = s.voice.step();
        if (!f.playing)
            end(i);
        else
            platform::setChipChannel(CHANNELS[i], f.rate, f.volume, s.pan, f.duty);
    }
}

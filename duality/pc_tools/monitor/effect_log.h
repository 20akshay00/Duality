// EffectLog: the sound effects started recently and when each ends, for the resource
// monitor's Audio panel. PC only: the PC host's audio (platform/pc/audio.cpp) reports every
// effect it is asked to play, and pc_tools.cpp records it here, so the DS build carries none of this.
//
// "Playing" is by the engine's clock (audio::frame()): an effect counts until its
// length at its pitch has passed. It can't see an effect Maxmod cut short for want
// of a channel. A full log overwrites the record that ends first.

#pragma once

#include <cstdint>

struct SoundEntry;

struct PlayingEffect
{
    const SoundEntry *sound;
    int framesLeft;
};

class EffectLog
{
public:
    static constexpr int RECORDS = 16; // the DS's hardware channels

    // An effect started at frame `now`, lasting `frames`; `handle`: the platform's,
    // for stop() (0: none).
    void record(const SoundEntry &sound, int frames, int handle, uint32_t now)
    {
        Record *slot = &records_[0];
        for (Record &r : records_)
            if (r.endFrame < slot->endFrame)
                slot = &r; // ended records have the smallest endFrame
        *slot = {&sound, now + uint32_t(frames), handle};
    }

    // The effect with this handle was stopped early.
    void stop(int handle)
    {
        for (Record &r : records_)
            if (handle && r.handle == handle)
                r = {};
    }

    void clear()
    {
        for (Record &r : records_)
            r = {};
    }

    // The effects still playing at frame `now`: up to `max` into `out`; returns how many.
    int playing(uint32_t now, PlayingEffect *out, int max) const
    {
        int n = 0;
        for (const Record &r : records_)
            if (r.sound && r.endFrame > now && n < max)
                out[n++] = {r.sound, int(r.endFrame - now)};
        return n;
    }

private:
    struct Record
    {
        const SoundEntry *sound = nullptr;
        uint32_t endFrame = 0;
        int handle = 0;
    };
    Record records_[RECORDS];
};

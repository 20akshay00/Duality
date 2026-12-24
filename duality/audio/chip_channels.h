// ChipChannels: the hardware channels chip sounds play on (audio/chip_sound.h), and the
// sounds playing on them, stepped once a frame (audio::update). Part of audio.cpp's state;
// games use audio::play and AudioStreamPlayer, which pass chip sounds here.
//
// Square waves play on channels 8 and 9, noise on 14 and 15: four channels, taken from Maxmod
// at start-up in a game that has chip sounds (Maxmod keeps the other 12 for music and recorded
// effects). A sound goes to a free channel of its kind; when both are busy, the one that started
// first is cut off for it.

#pragma once

#include "duality/audio/chip_voice.h"

#include <cstdint>

class ChipChannels
{
public:
    static constexpr int COUNT = 4;
    static constexpr uint8_t CHANNELS[COUNT] = {8, 9, 14, 15}; // two squares, two noise
    static constexpr uint16_t MASK = (1u << 8) | (1u << 9) | (1u << 14) | (1u << 15);
    // Handles have this bit set (Maxmod's effect handles are 16-bit): audio::stopEffect tells them apart.
    static constexpr int HANDLE_BIT = 1 << 30;

    // Starts `sound` now (its first frame), cutting off the oldest sound of its kind if both
    // channels are busy. Returns a handle for stop().
    // `pan`: the hardware's, 0 (left) to 127 (right).
    int play(const ChipSound &sound, fx12 volume, fx12 pitch, int pan);
    // A playing sound's volume and pan, from its next frame (nothing if it has ended).
    void setLevels(int handle, fx12 volume, int pan);
    void stop(int handle); // nothing if that sound has ended
    // The next frame of every sound playing (a sound started since the last update keeps its
    // first frame until this one).
    void update();
    bool playing(int handle) const;

private:
    struct Slot
    {
        ChipVoice voice;
        int handle = 0;      // 0: free
        uint32_t serial = 0; // when it started (the oldest is cut off first)
        bool fresh = false;  // started since the last update
        int pan = 64;
    };
    void end(int slot);

    Slot slots_[COUNT];
    uint32_t serial_ = 0;
};

// EffectPlayback: one effect a node keeps hold of (a recording in RAM or a chip sound): starts and
// stops it, gives it a new volume and pan while it plays, and knows when it has ended. The
// AudioStreamPlayer nodes hold one each.
//
//     playback_.start(effect, volume, pitch, pan);
//     ... each frame:
//     if (!playback_.follow(volume, pan))   // sent only when they changed
//         ...                               // it has ended

#pragma once

#include "duality/audio/audio.h"

#include <cstdint>

class EffectPlayback
{
public:
    // Stops the effect it holds, if any, and starts `effect`.
    void start(const SoundEntry &effect, fx12 volume, fx12 pitch, fx12 pan);
    void stop();
    // The effect's volume and pan now, and the game's effects volume. False once it has ended.
    bool follow(fx12 volume, fx12 pan);
    int framesLeft() const { return int(int32_t(endsAt_ - audio::frame())); } // (wraps safely)

private:
    int handle_ = 0;      // 0: none, or it couldn't start (its time still runs)
    uint32_t endsAt_ = 0; // audio::frame() then
    fx12 volume_ = 1, pan_ = 0, effectsVolume_ = 1; // as last sent
};

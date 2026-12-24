#include "duality/audio/effect_playback.h"

void EffectPlayback::start(const SoundEntry &effect, fx12 volume, fx12 pitch, fx12 pan)
{
    stop();
    handle_ = audio::startEffect(effect, volume, pitch, pan);
    endsAt_ = audio::frame() + uint32_t(audio::effectFrames(effect, pitch));
    volume_ = volume;
    pan_ = pan;
    effectsVolume_ = audio::effectsVolume();
}

void EffectPlayback::stop()
{
    audio::stopEffect(handle_);
    handle_ = 0;
}

bool EffectPlayback::follow(fx12 volume, fx12 pan)
{
    if (framesLeft() <= 0)
    {
        handle_ = 0;
        return false;
    }
    if (volume != volume_ || pan != pan_ || audio::effectsVolume() != effectsVolume_)
    {
        audio::setEffectLevels(handle_, volume, pan);
        volume_ = volume;
        pan_ = pan;
        effectsVolume_ = audio::effectsVolume();
    }
    return true;
}

// AssetAudio: plays a sound effect in the editor (the Play button of a file in sounds/, and of an
// AudioStreamPlayer: sound_preview.h), as the build converts it: mono, at most 22050 Hz (sound_converter.h). What
// you hear is what the DS plays, short of Maxmod's mixing. One sound at a time; SDL's
// audio starts the first time something plays.

#pragma once

#include "duality/asset_pipeline/sound/sound_converter.h"

#include <SDL3/SDL.h>

#include <string>

class AssetAudio
{
public:
    AssetAudio() = default;
    ~AssetAudio() { stop(); }
    AssetAudio(const AssetAudio &) = delete;
    AssetAudio &operator=(const AssetAudio &) = delete;

    // How a node plays its sound: a player's volume, pitch and pan (-1 left, 1 right).
    struct Levels
    {
        float volume = 1, pitch = 1, pan = 0;
    };
    // Plays `pcm` from its start, stopping what played. False, with `error`, if it can't.
    bool play(const Pcm &pcm, std::string &error);
    // The same as a node plays it, in stereo: as on the DS, a centred sound is at half its level in each
    // speaker, a panned one at all of it in one.
    bool play(const Pcm &pcm, const Levels &levels, std::string &error);
    void stop();
    bool playing() const;

private:
    bool start(const float *samples, size_t count, int channels, int rate, std::string &error);

    SDL_AudioStream *stream_ = nullptr;
    bool audioStarted_ = false;
};

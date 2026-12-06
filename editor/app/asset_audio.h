// AssetAudio: plays a sound effect in the editor (the inspector's Play button for a file
// in sounds/), as the build converts it: mono, at most 22050 Hz (sound_converter.h). What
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

    // Plays `pcm` from its start, stopping what played. False, with `error`, if it can't.
    bool play(const Pcm &pcm, std::string &error);
    void stop();
    bool playing() const;

private:
    SDL_AudioStream *stream_ = nullptr;
    bool audioStarted_ = false;
};

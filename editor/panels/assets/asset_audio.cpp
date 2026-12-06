#include "editor/panels/assets/asset_audio.h"

bool AssetAudio::play(const Pcm &pcm, std::string &error)
{
    stop();
    if (pcm.samples.empty() || pcm.rate <= 0)
    {
        error = "no samples";
        return false;
    }
    if (!audioStarted_)
    {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        {
            error = SDL_GetError();
            return false;
        }
        audioStarted_ = true;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, pcm.rate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_)
    {
        error = SDL_GetError();
        return false;
    }
    SDL_PutAudioStreamData(stream_, pcm.samples.data(), int(pcm.samples.size() * sizeof(float)));
    SDL_FlushAudioStream(stream_);
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void AssetAudio::stop()
{
    if (stream_)
    {
        SDL_DestroyAudioStream(stream_); // closes its device too
        stream_ = nullptr;
    }
}

bool AssetAudio::playing() const { return stream_ && SDL_GetAudioStreamQueued(stream_) > 0; }

#include "editor/canvas/preview/asset_audio.h"

#include <algorithm>
#include <vector>

bool AssetAudio::play(const Pcm &pcm, std::string &error)
{
    return start(pcm.samples.data(), pcm.samples.size(), 1, pcm.rate, error);
}

bool AssetAudio::play(const Pcm &pcm, const Levels &levels, std::string &error)
{
    const float pan = std::clamp(levels.pan, -1.0f, 1.0f);
    const float left = levels.volume * (1 - pan) / 2, right = levels.volume * (1 + pan) / 2;
    std::vector<float> stereo;
    stereo.reserve(pcm.samples.size() * 2);
    for (float s : pcm.samples)
    {
        stereo.push_back(s * left);
        stereo.push_back(s * right);
    }
    return start(stereo.data(), stereo.size(), 2, int(float(pcm.rate) * levels.pitch), error);
}

bool AssetAudio::start(const float *samples, size_t count, int channels, int rate, std::string &error)
{
    stop();
    if (count == 0 || rate <= 0)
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
    const SDL_AudioSpec spec{SDL_AUDIO_F32, channels, rate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_)
    {
        error = SDL_GetError();
        return false;
    }
    SDL_PutAudioStreamData(stream_, samples, int(count * sizeof(float)));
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

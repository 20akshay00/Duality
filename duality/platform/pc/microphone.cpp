// The microphone in the PC host: SDL3's default recording device, opened while the game uses
// the microphone, as 8-bit signed mono at MIC_RATE (SDL converts from whatever the device
// gives). Each frame takes what arrived since the last: the level from the newest frame's worth
// (core/input/mic_level.h, as on the DS), and all of it to a recording. Without a device (or
// with --mute: SDL's dummy driver) the level stays 0; M held over the game's window, or the
// monitor's Blow, is a blow at full level.

#include "duality/platform/platform.h"

#include "duality/core/input/mic_level.h"
#include "duality/platform/pc/pc_console.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

SDL_AudioStream *mic = nullptr;
std::vector<int8_t> heard;
int8_t *recordTo = nullptr;
int recordCapacity = 0, recorded = 0;
int lastLevel = 0;

} // namespace

PcConsole &pcConsole()
{
    static PcConsole c;
    return c;
}

int pollMicrophone(bool blowKey)
{
    PcConsole &c = pcConsole();
    if (!c.micActive)
    {
        c.micLevel = 0;
        return 0;
    }
    if (mic)
    {
        const int available = SDL_GetAudioStreamAvailable(mic);
        if (available > 0)
        {
            heard.resize(size_t(available));
            const int got = SDL_GetAudioStreamData(mic, heard.data(), available);
            if (got > 0)
            {
                if (recordTo && recorded < recordCapacity)
                {
                    const int copy = got < recordCapacity - recorded ? got : recordCapacity - recorded;
                    std::memcpy(recordTo + recorded, heard.data(), size_t(copy));
                    recorded += copy;
                }
                const int frame = platform::MIC_RATE / 60;
                const int n = got < frame ? got : frame;
                lastLevel = micLevelOf(heard.data() + (got - n), n);
            }
        }
    }
    c.micLevel = blowKey || c.blowFromMonitor ? 4096 : lastLevel;
    return c.micLevel;
}

namespace platform {

bool micStarting() { return false; }

void setMicActive(bool on)
{
    PcConsole &c = pcConsole();
    if (on == c.micActive)
        return;
    c.micActive = on;
    lastLevel = 0;
    if (on)
    {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
            return;
        const SDL_AudioSpec spec{SDL_AUDIO_S8, 1, MIC_RATE};
        mic = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr, nullptr);
        if (!mic)
        {
            std::fprintf(stderr, "duality: no microphone (%s): the level stays 0 (M is a blow)\n", SDL_GetError());
            return;
        }
        SDL_ResumeAudioStreamDevice(mic);
        c.micOpen = true;
    }
    else if (mic)
    {
        SDL_DestroyAudioStream(mic);
        mic = nullptr;
        c.micOpen = false;
    }
}

void recordMic(int8_t *to, int capacity)
{
    recordTo = to;
    if (!to)
        return; // stopped: micRecorded() keeps the count
    recordCapacity = capacity;
    recorded = 0;
}

int micRecorded() { return recorded; }

} // namespace platform

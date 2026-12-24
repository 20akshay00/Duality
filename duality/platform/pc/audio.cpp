// Sound in the PC host: Maxmod's headless build (third_party/maxmod, compiled as C),
// the same player as on the DS with a software mixer, fed into an SDL3 audio
// stream (docs/learning/sound.html, section 9). It plays the PC version of the soundbank
// (mmutil without -d), whose IDs the generated sound.cpp gives.
//
// SDL asks for audio on its own thread (the callback below) with the stream's
// lock held; game-thread calls into Maxmod take the same lock, so the two never
// run at once. Without an audio device the host runs silently.
//
// Chip sounds (audio/chip_sound.h) and played recordings are mixed by ds_sound/ (chip_mixer.h,
// sample_mixer.h: no SDL, so the tests check their levels) and added to Maxmod's mix.
//
// For checking what it plays: with the environment variable DUALITY_AUDIO_DUMP set
// to a file name, everything mixed is also written there (raw: signed 8-bit stereo,
// 32,768 Hz). In a replay, whose frames run faster than sound plays, the file gets one
// frame's sound per frame (pc_audio::frameShown), so it is the same on every run.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"
#include "duality/platform/pc/ds_sound/chip_mixer.h"
#include "duality/platform/pc/ds_sound/sample_mixer.h"
#include "duality/platform/pc/host_options.h"
#include "duality/platform/pc/pc_audio.h"
#include "duality/platform/pc/pc_tool_hooks.h"

#include <SDL3/SDL.h>
#include <maxmod_headless.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

constexpr int RATE = 32768;   // mixing rate
// Maxmod's mixing channels, for the song and effects together. Not 32: headless
// Maxmod v1.25 computes its channel mask as (1U << channels) - 1, which for 32 shifts
// a 32-bit value by 32 (undefined; 0 on x86: no channel is ever free, total silence).
// 30 is also the DS's limit in its extended mixing mode.
constexpr int CHANNELS = 30;

SDL_AudioStream *stream = nullptr;
std::vector<int8_t> mixBuffer;
std::FILE *dump = nullptr; // DUALITY_AUDIO_DUMP
bool mixedByFrame = false; // a replay's dump: mixed once a frame, never by SDL
bool maxmodReady = false;  // false when the game has only streamed music (no soundbank)

// Tells the resource monitor (pc_tools) of an effect asked for.
void logEffect(int id, int rate, int handle)
{
    if (pcToolHooks().effectStarted)
        pcToolHooks().effectStarted(id, rate, handle);
}

// The PCM stream (recorded music), mixed over Maxmod's output: its frames taken at its own
// rate (nearest frame; the stream's rate is at most the mixing rate).
platform::PcmFill pcmFill = nullptr;
int pcmChannels = 0;
uint32_t pcmStep = 0;     // stream frames per output frame, 16.16
uint32_t pcmFraction = 0; // how far into the current stream frame, 16.16
int16_t pcmCurrent[2] = {}; // the current stream frame (left, right)
std::vector<int16_t> pcmBuffer;

void mixPcm(int8_t *out, int frames)
{
    // The stream frames this call moves past, asked for at once.
    const int advances = int((uint64_t(pcmFraction) + uint64_t(pcmStep) * uint32_t(frames)) >> 16);
    pcmBuffer.assign(size_t(advances) * size_t(pcmChannels), 0);
    if (advances > 0)
        pcmFill(pcmBuffer.data(), advances);
    int next = 0;
    for (int i = 0; i < frames; i++)
    {
        for (int c = 0; c < 2; c++)
        {
            const int mixed = out[i * 2 + c] + (pcmCurrent[c] >> 8);
            out[i * 2 + c] = int8_t(mixed < -128 ? -128 : mixed > 127 ? 127 : mixed);
        }
        pcmFraction += pcmStep;
        while (pcmFraction >= 0x10000 && next < advances)
        {
            pcmFraction -= 0x10000;
            const size_t at = size_t(next++) * size_t(pcmChannels);
            pcmCurrent[0] = pcmBuffer[at];
            pcmCurrent[1] = pcmBuffer[at + size_t(pcmChannels - 1)];
        }
    }
}

ChipMixer chips;        // the tone and noise channels
SampleMixer recordings; // platform::playSamples

// The next `frames` frames into mixBuffer (8-bit stereo: 2 bytes a frame), and into the dump.
void mixNext(int frames)
{
    mixBuffer.assign(size_t(frames) * 2, 0);
    if (maxmodReady)
        mmMix(mixBuffer.data(), mm_word(frames));
    if (pcmFill)
        mixPcm(mixBuffer.data(), frames);
    chips.mix(mixBuffer.data(), frames, RATE);
    recordings.mix(mixBuffer.data(), frames);
    if (dump)
    {
        std::fwrite(mixBuffer.data(), 1, mixBuffer.size(), dump);
        std::fflush(dump);
    }
}

// SDL wants `additional` more bytes.
void SDLCALL fill(void *, SDL_AudioStream *s, int additional, int)
{
    if (additional <= 0 || mixedByFrame)
        return;
    mixNext(additional / 2);
    SDL_PutAudioStreamData(s, mixBuffer.data(), int(mixBuffer.size()));
}

// Maxmod calls from the game's thread, while the mixer isn't running.
struct AudioStreamLock
{
    AudioStreamLock() { SDL_LockAudioStream(stream); }
    ~AudioStreamLock() { SDL_UnlockAudioStream(stream); }
};

} // namespace

namespace pc_audio {

void setPaused(bool paused)
{
    if (!stream)
        return;
    if (paused)
        SDL_PauseAudioStreamDevice(stream);
    else
        SDL_ResumeAudioStreamDevice(stream);
}

void frameShown()
{
    if (!stream || !mixedByFrame)
        return;
    AudioStreamLock lock;
    mixNext(RATE / 60);
}

} // namespace pc_audio

namespace platform {

void initAudio(const uint8_t *bank, uint32_t size)
{
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
    {
        std::fprintf(stderr, "duality: no audio (%s); running silently\n", SDL_GetError());
        return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_S8, 2, RATE};
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, fill, nullptr);
    if (!stream)
    {
        std::fprintf(stderr, "duality: no audio device (%s); running silently\n", SDL_GetError());
        return;
    }
    if (size > 0) // else only streamed music: no Maxmod
    {
        const bool ok = mmInitDefaultMem(reinterpret_cast<mm_addr>(const_cast<uint8_t *>(bank)), CHANNELS, RATE,
                                         MM_OUTFMT_STEREO_S8);
        DL_ASSERT(ok, "Maxmod couldn't read the soundbank");
        maxmodReady = true;
    }
    if (const char *path = std::getenv("DUALITY_AUDIO_DUMP"))
    {
        dump = std::fopen(path, "wb");
        mixedByFrame = dump && hostOptions().headless();
    }
    SDL_ResumeAudioStreamDevice(stream);
}

int playEffect(int id, int volume, int pan, int rate, bool interruptible)
{
    if (!stream)
    {
        logEffect(id, rate, 0); // silent, but the game asked for it
        return 0;
    }
    AudioStreamLock lock;
    mm_sound_effect sound{};
    sound.id = mm_hword(id);
    sound.rate = mm_hword(rate);
    sound.handle = 0;
    sound.volume = mm_byte(volume);
    sound.panning = mm_byte(pan);
    const mm_sfxhand handle = mmEffectEx(&sound);
    if (handle && interruptible)
        mmEffectRelease(handle);
    logEffect(id, rate, interruptible ? 0 : handle);
    return handle;
}

int playSamples(int8_t *samples, int count, int sampleRate, int volume, int pan, int rate)
{
    if (!stream || count <= 0)
        return 0;
    AudioStreamLock lock;
    return recordings.play(samples, count, sampleRate, volume, pan, rate, RATE);
}

void stopEffect(int handle)
{
    if (handle & SampleMixer::HANDLE_BIT)
    {
        if (!stream)
            return;
        AudioStreamLock lock;
        recordings.stop(handle);
        return;
    }
    if (pcToolHooks().effectStopped)
        pcToolHooks().effectStopped(handle);
    if (!stream)
        return;
    AudioStreamLock lock;
    mmEffectCancel(mm_sfxhand(handle));
}

void setEffectLevels(int handle, int volume, int pan)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    if (handle & SampleMixer::HANDLE_BIT)
    {
        recordings.setLevels(handle, volume, pan);
        return;
    }
    mmEffectVolume(mm_sfxhand(handle), mm_word(volume));
    mmEffectPanning(mm_sfxhand(handle), mm_byte(pan));
}

void startMusic(int id, bool loop)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmStart(mm_word(id), loop ? MM_PLAY_LOOP : MM_PLAY_ONCE);
}

void stopMusic()
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmStop();
}

void setMusicVolume(int volume)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmSetModuleVolume(mm_word(volume));
}

bool musicPlaying()
{
    if (!stream)
        return false;
    AudioStreamLock lock;
    return mmActive();
}

void startPcmStream(int rate, int channels, PcmFill fill)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    pcmFill = fill;
    pcmChannels = channels;
    pcmStep = uint32_t((uint64_t(rate) << 16) / RATE);
    pcmFraction = 0;
    pcmCurrent[0] = pcmCurrent[1] = 0;
}

void stopPcmStream()
{
    if (!stream)
        return;
    AudioStreamLock lock;
    pcmFill = nullptr;
}

void reserveChipChannels(uint16_t) {} // (headless Maxmod mixes its own channels: no clash)

void startChipChannel(int channel, bool noise, int rate, int volume, int pan, int duty)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chips.start(channel, noise, rate, volume, pan, duty);
}

void setChipChannel(int channel, int rate, int volume, int pan, int duty)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chips.set(channel, rate, volume, pan, duty);
}

void stopChipChannel(int channel)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chips.stop(channel);
}

void startJingle(int id)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmJingleStart(mm_word(id), MM_PLAY_ONCE);
}

void stopJingle()
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmJingleStop();
}

void setJingleVolume(int volume)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    mmSetJingleVolume(mm_word(volume));
}

bool jinglePlaying()
{
    if (!stream)
        return false;
    AudioStreamLock lock;
    return mmJingleActive();
}

} // namespace platform

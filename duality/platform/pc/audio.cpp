// Sound in the PC host: Maxmod's headless build (third_party/maxmod, compiled as C),
// the same player as on the DS with a software mixer, fed into an SDL3 audio
// stream (docs/sound.html, section 9). It plays the PC version of the soundbank
// (mmutil without -d), whose IDs the generated sound.cpp gives.
//
// SDL asks for audio on its own thread (the callback below) with the stream's
// lock held; game-thread calls into Maxmod take the same lock, so the two never
// run at once. Without an audio device the host runs silently.
//
// Chip sounds (audio/chip_sound.h): the DS's tone and noise channels emulated (audio/
// psg_channel.h) and added to Maxmod's mix at the level a recorded effect of the same volume
// has there (one hardware channel each on the DS).
//
// For checking what it plays: with the environment variable DUALITY_AUDIO_DUMP set
// to a file name, everything mixed is also written there (raw: signed 8-bit stereo,
// 32,768 Hz).

#include "duality/platform/platform.h"

#include "duality/audio/audio.h"
#include "duality/audio/psg_channel.h"
#include "duality/core/assert.h"
#include "duality/platform/pc/pc_audio.h"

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
bool maxmodReady = false;  // false when the game has only streamed music (no soundbank)
EffectLog effectLog_;       // for the resource monitor

// Records an effect in the log: its sound entry (by Maxmod's ID) and its length at
// this rate (1024: as recorded; higher: faster, so shorter).
void logEffect(int id, int rate, int handle)
{
    const SoundBankData *bank = audio::bank();
    if (!bank)
        return;
    for (int i = 0; i < bank->count; i++)
    {
        const SoundEntry &e = bank->entries[i];
        if (e.kind == SoundKind::Effect && e.id == id)
        {
            const int frames = int((int64_t(e.frames) * 1024 + rate - 1) / rate);
            effectLog_.record(e, frames, handle, audio::frame());
            return;
        }
    }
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

// The chip channels (8-15), added to the mix. Headless Maxmod mixes a full-scale sample at full
// volume, centred, to about 16 of the 8-bit output's 127 (its mixer divides by 256 x 256 x 4);
// a chip channel at full volume (0x7FFF) is a full-scale sample: >> 11.
PsgChannel chipChannels[16];

void mixChips(int8_t *out, int frames)
{
    bool any = false;
    for (int c = 8; c < 16; c++)
        any = any || chipChannels[c].active();
    if (!any)
        return;
    for (int i = 0; i < frames; i++)
    {
        int sum = 0;
        for (int c = 8; c < 16; c++)
            sum += chipChannels[c].next(RATE);
        const int add = (sum + (1 << 10)) >> 11;
        for (int k = 0; k < 2; k++)
        {
            const int mixed = out[i * 2 + k] + add;
            out[i * 2 + k] = int8_t(mixed < -128 ? -128 : mixed > 127 ? 127 : mixed);
        }
    }
}

// Recordings played back (platform::playSamples): 8-bit samples stepped at their rate x pitch
// (nearest sample), at the level Maxmod mixes an effect of that volume (sample x volume / 2048:
// its divisor, centred). Handles have bit 29 set (Maxmod's are 16-bit).
constexpr int SAMPLE_HANDLE = 1 << 29;
struct SamplePlay
{
    const int8_t *samples = nullptr;
    int count = 0;
    uint64_t position = 0, step = 0; // 32.32 fixed point, in samples
    int volume = 0;
    int handle = 0; // 0: free
};
SamplePlay samplePlays[4];
int sampleSerial = 0;

void mixSamples(int8_t *out, int frames)
{
    for (SamplePlay &p : samplePlays)
    {
        if (!p.handle)
            continue;
        for (int i = 0; i < frames; i++)
        {
            const uint64_t at = p.position >> 32;
            if (at >= uint64_t(p.count))
            {
                p.handle = 0;
                break;
            }
            const int add = p.samples[at] * p.volume / 2048;
            for (int k = 0; k < 2; k++)
            {
                const int mixed = out[i * 2 + k] + add;
                out[i * 2 + k] = int8_t(mixed < -128 ? -128 : mixed > 127 ? 127 : mixed);
            }
            p.position += p.step;
        }
    }
}

// SDL wants `additional` more bytes: Maxmod mixes them (8-bit stereo: 2 bytes a frame).
void SDLCALL fill(void *, SDL_AudioStream *s, int additional, int)
{
    if (additional <= 0)
        return;
    const int frames = additional / 2;
    mixBuffer.assign(size_t(frames) * 2, 0);
    if (maxmodReady)
        mmMix(mixBuffer.data(), mm_word(frames));
    if (pcmFill)
        mixPcm(mixBuffer.data(), frames);
    mixChips(mixBuffer.data(), frames);
    mixSamples(mixBuffer.data(), frames);
    SDL_PutAudioStreamData(s, mixBuffer.data(), frames * 2);
    if (dump)
    {
        std::fwrite(mixBuffer.data(), 1, mixBuffer.size(), dump);
        std::fflush(dump);
    }
}

// Maxmod calls from the game's thread, while the mixer isn't running.
struct AudioStreamLock
{
    AudioStreamLock() { SDL_LockAudioStream(stream); }
    ~AudioStreamLock() { SDL_UnlockAudioStream(stream); }
};

} // namespace

namespace pc_audio {

const EffectLog &effectLog() { return effectLog_; }

void setPaused(bool paused)
{
    if (!stream)
        return;
    if (paused)
        SDL_PauseAudioStreamDevice(stream);
    else
        SDL_ResumeAudioStreamDevice(stream);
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
        dump = std::fopen(path, "wb");
    SDL_ResumeAudioStreamDevice(stream);
}

int playEffect(int id, int volume, int rate, bool interruptible)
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
    sound.panning = 128;
    const mm_sfxhand handle = mmEffectEx(&sound);
    if (handle && interruptible)
        mmEffectRelease(handle);
    logEffect(id, rate, interruptible ? 0 : handle);
    return handle;
}

int playSamples(const int8_t *samples, int count, int sampleRate, int volume, int rate)
{
    if (!stream || count <= 0)
        return 0;
    AudioStreamLock lock;
    sampleSerial = (sampleSerial + 1) & 0xFFFFF;
    const int slot = sampleSerial & 3; // the oldest of the four
    SamplePlay &p = samplePlays[slot];
    p.samples = samples;
    p.count = count;
    p.position = 0;
    p.step = (uint64_t(sampleRate) * uint64_t(rate) << 22) / RATE; // (rate / 1024) << 32
    p.volume = volume;
    p.handle = SAMPLE_HANDLE | (sampleSerial << 2) | slot;
    return p.handle;
}

void stopEffect(int handle)
{
    if (handle & SAMPLE_HANDLE)
    {
        if (!stream)
            return;
        AudioStreamLock lock;
        SamplePlay &p = samplePlays[handle & 3];
        if (p.handle == handle)
            p.handle = 0;
        return;
    }
    effectLog_.stop(handle);
    if (!stream)
        return;
    AudioStreamLock lock;
    mmEffectCancel(mm_sfxhand(handle));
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

void startChipChannel(int channel, bool noise, int rate, int volume, int duty)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chipChannels[channel].start(noise ? ChipWave::Noise : ChipWave::Square, rate, volume, duty);
}

void setChipChannel(int channel, int rate, int volume, int duty)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chipChannels[channel].set(rate, volume, duty);
}

void stopChipChannel(int channel)
{
    if (!stream)
        return;
    AudioStreamLock lock;
    chipChannels[channel].stop();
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

bool jinglePlaying()
{
    if (!stream)
        return false;
    AudioStreamLock lock;
    return mmJingleActive();
}

} // namespace platform

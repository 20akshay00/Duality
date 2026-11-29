// Sound on the DS: Maxmod (docs/sound.html). The ARM7 program (BlocksDS'
// arm7_maxmod.elf, chosen in duality.mk) plays modules and effects on the 16
// hardware channels; libmm9, here on the ARM9, sends it commands through the FIFO.
// The soundbank is in main RAM (compiled into the program), so "loading" a sound
// only tells Maxmod where it is; it's done once per sound, on first use. Recorded music
// is a PCM stream (startPcmStream), decoded by audio/music_stream.cpp.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"

#include <maxmod9.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/sound.h>

namespace {

constexpr int MAX_IDS = 4096; // per kind (sample and module IDs)
bool effectLoaded[MAX_IDS];
bool musicLoaded[MAX_IDS];

} // namespace

namespace platform {

void initAudio(const uint8_t *bank, uint32_t size)
{
    if (size == 0) // only streamed music: Maxmod still runs the stream
        mmInitNoSoundbank();
    else
        mmInitDefaultMem(reinterpret_cast<mm_addr>(const_cast<uint8_t *>(bank)));
}

// The PCM stream: Maxmod plays it on hardware channels of its own and asks for samples
// from its timer interrupt (timer 0; timers 2-3 are platform::ticks).
namespace {

PcmFill pcmFill = nullptr;
bool pcmOpen = false;

mm_word fillStream(mm_word length, mm_addr dest, mm_stream_formats)
{
    if (pcmFill)
        pcmFill(static_cast<int16_t *>(dest), int(length)); // it writes silence for what it lacks
    return length;
}

} // namespace

void startPcmStream(int rate, int channels, PcmFill fill)
{
    stopPcmStream();
    pcmFill = fill;
    mm_stream stream{};
    stream.sampling_rate = mm_word(rate);
    // Frames Maxmod keeps ahead (a multiple of 16): 1/32 s at 32 kHz. Smaller means shorter
    // interrupts (each decodes what was played since the last), so they hold up the main loop's
    // VBlank work for less time.
    stream.buffer_length = 1024;
    stream.callback = fillStream;
    stream.format = channels == 2 ? MM_STREAM_16BIT_STEREO : MM_STREAM_16BIT_MONO;
    stream.timer = MM_TIMER0;
    stream.manual = 0; // filled from the timer interrupt
    mmStreamOpen(&stream);
    pcmOpen = true;
}

void stopPcmStream()
{
    if (pcmOpen)
        mmStreamClose();
    pcmOpen = false;
    pcmFill = nullptr;
}

int playEffect(int id, int volume, int rate, bool interruptible)
{
    DL_ASSERT(id >= 0 && id < MAX_IDS, "playEffect: sample ID %d out of range", id);
    if (!effectLoaded[id])
    {
        mmLoadEffect(mm_word(id));
        effectLoaded[id] = true;
    }
    mm_sound_effect sound{};
    sound.id = mm_hword(id);
    sound.rate = mm_hword(rate);
    sound.handle = 0; // a new handle
    sound.volume = mm_byte(volume);
    sound.panning = 128; // centre
    const mm_sfxhand handle = mmEffectEx(&sound);
    if (handle && interruptible)
        mmEffectRelease(handle); // may be cut short when all channels are busy
    return handle;
}

void stopEffect(int handle) { mmEffectCancel(mm_sfxhand(handle)); }

// A recording: Maxmod plays samples from outside the soundbank given their description, which
// must stay valid while they play (one per playing recording: a few slots, reused in turn).
namespace {
mm_ds_sample recordingSamples[4];
int nextRecordingSample = 0;
} // namespace

int playSamples(const int8_t *samples, int count, int sampleRate, int volume, int rate)
{
    if (count < 4)
        return 0;
    mm_ds_sample &s = recordingSamples[nextRecordingSample];
    nextRecordingSample = (nextRecordingSample + 1) % 4;
    s.loop_start = 0;
    s.length = mm_word(count / 4); // in words: 4 samples of 8 bits
    s.format = 0;                  // 8-bit PCM
    s.repeat_mode = 2;             // one shot
    s.base_rate = mm_hword(sampleRate * 1024 / 32768);
    s.data = reinterpret_cast<mm_addr>(const_cast<int8_t *>(samples));
    DC_FlushRange(samples, uint32_t(count)); // the ARM7 reads main RAM, not the ARM9's cache
    mm_sound_effect sound{};
    sound.rate = mm_hword(rate);
    sound.handle = 0;
    sound.volume = mm_byte(volume);
    sound.panning = 128;
    sound.sample = &s;
    return mmEffectEx(&sound);
}

void startMusic(int id, bool loop)
{
    DL_ASSERT(id >= 0 && id < MAX_IDS, "startMusic: module ID %d out of range", id);
    if (!musicLoaded[id])
    {
        mmLoad(mm_word(id));
        musicLoaded[id] = true;
    }
    mmStart(mm_word(id), loop ? MM_PLAY_LOOP : MM_PLAY_ONCE);
}

void stopMusic() { mmStop(); }

void setMusicVolume(int volume) { mmSetModuleVolume(mm_word(volume)); }

bool musicPlaying() { return mmActive(); }

void startJingle(int id)
{
    DL_ASSERT(id >= 0 && id < MAX_IDS, "startJingle: module ID %d out of range", id);
    if (!musicLoaded[id])
    {
        mmLoad(mm_word(id));
        musicLoaded[id] = true;
    }
    mmJingleStart(mm_word(id), MM_PLAY_ONCE);
}

void stopJingle() { mmJingleStop(); }

bool jinglePlaying() { return mmJingleActive(); }

// Chip sounds: libnds's sound commands, which BlocksDS' ARM7 program (with Maxmod) also
// handles, writing the channel's registers. Starting one waits for the ARM7's reply (a few
// microseconds); changes are sent without waiting, and only when they differ.
namespace {

struct ChipChannelState
{
    int rate = -1, volume = -1, duty = -1;
};
ChipChannelState chipState[16];

} // namespace

void reserveChipChannels(uint16_t channels) { mmLockChannels(channels); }

void startChipChannel(int channel, bool noise, int rate, int volume, int duty)
{
    if (noise)
        soundPlayNoiseChannel(channel, u16(rate), u8(volume), 64);
    else
        soundPlayPSGChannel(channel, DutyCycle(duty), u16(rate), u8(volume), 64);
    chipState[channel] = {rate, volume, duty};
}

void setChipChannel(int channel, int rate, int volume, int duty)
{
    ChipChannelState &s = chipState[channel];
    if (rate != s.rate)
        soundSetFreq(channel, u16(rate));
    if (volume != s.volume)
        soundSetVolume(channel, u8(volume));
    if (duty != s.duty)
        soundSetWaveDuty(channel, DutyCycle(duty));
    s = {rate, volume, duty};
}

void stopChipChannel(int channel)
{
    soundKill(channel);
    chipState[channel] = {};
}

} // namespace platform

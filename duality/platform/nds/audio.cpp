// Sound on the DS: Maxmod (docs/learning/sound.html). The ARM7 program (BlocksDS'
// arm7_maxmod.elf, chosen in duality.mk) plays modules and effects on the 16
// hardware channels; libmm9, here on the ARM9, sends it commands through the FIFO.
// The soundbank is in main RAM (compiled into the program), so "loading" a sound
// only tells Maxmod where it is; it's done once per sound, on first use. Recorded music
// is a PCM stream (startPcmStream), decoded by audio/music_stream.cpp.

#include "duality/platform/nds/microphone.h"
#include "duality/platform/platform.h"

#include "duality/core/assert.h"

#include <maxmod9.h>
#include <mm_mas.h>
#include <nds/arm9/cache.h>
#include <nds/arm9/sound.h>

#include <cstring>

namespace {

constexpr int MAX_IDS = 4096; // per kind (sample and module IDs)
bool effectLoaded[MAX_IDS];
bool musicLoaded[MAX_IDS];

// A soundbank of one sample that is never loaded, for a game without Maxmod sounds of its own: the
// ARM7 refuses every effect whose ID isn't below the bank's sample count, even one played from an
// address (a recording), so a bank of none would play no recordings. Words: 1 sample and 0 modules,
// two reserved (not checked), sample 0's offset (never read), no names dictionary.
alignas(4) mm_word oneSampleBank[5] = {1, 0, 0, 0, 0xFFFFFFFF};

// Maxmod halts the program ("Maxmod not initialized") if it's called before mmInit. A game with no
// sounds never starts it, yet the Wi-Fi link stops the sound before a build arrives (dlreceive has
// none): the stops below do nothing until initAudio.
bool maxmodStarted = false;

} // namespace

namespace platform {

void initAudio(const uint8_t *bank, uint32_t size)
{
    maxmodStarted = true;
    if (size == 0) // only streamed music or recordings: Maxmod still runs them
        mmInitDefaultMem(oneSampleBank);
    else
        mmInitDefaultMem(reinterpret_cast<mm_addr>(const_cast<uint8_t *>(bank)));
}

// The PCM stream: Maxmod plays it on hardware channels of its own and asks for samples
// from its timer interrupt (timer 0; timer 1 is the sampling profiler's, timers 2 and 3 are libnds's clock).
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

int playEffect(int id, int volume, int pan, int rate, bool interruptible)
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
    sound.panning = mm_byte(pan);
    const mm_sfxhand handle = mmEffectEx(&sound);
    if (handle && interruptible)
        mmEffectRelease(handle); // may be cut short when all channels are busy
    return handle;
}

void stopEffect(int handle) { mmEffectCancel(mm_sfxhand(handle)); }

void setEffectLevels(int handle, int volume, int pan)
{
    mmEffectVolume(mm_sfxhand(handle), mm_word(volume));
    mmEffectPanning(mm_sfxhand(handle), mm_byte(pan));
}

// A recording: this Maxmod (BlocksDS 1.25) plays a sample from outside the soundbank only as a MAS
// file of that one sample, the waveform inline right after its header (effect.c: mmEffectEx). The
// header goes into the SAMPLES_HEADER_BYTES the caller keeps before the samples: the prefix, the
// head (no orders, instruments or patterns; one sample), the head's one table entry, the sample's
// info (MSL ID 0xFFFF: its waveform follows), the DS sample (length, format, rate). Two plays of
// one recording write the same header.
namespace {
constexpr int MAS_HEAD_AT = sizeof(mm_mas_prefix);
constexpr int MAS_TABLE_AT = MAS_HEAD_AT + sizeof(mm_mas_head);
constexpr int MAS_INFO_AT = MAS_TABLE_AT + sizeof(mm_word);
constexpr int MAS_SAMPLE_AT = MAS_INFO_AT + sizeof(mm_mas_sample_info);
static_assert(MAS_SAMPLE_AT + sizeof(mm_mas_ds_sample) == SAMPLES_HEADER_BYTES,
              "platform::SAMPLES_HEADER_BYTES must be Maxmod's MAS header for one sample");
} // namespace

int playSamples(int8_t *samples, int count, int sampleRate, int volume, int pan, int rate)
{
    if (count < 4)
        return 0;
    uint8_t *mas = reinterpret_cast<uint8_t *>(samples) - SAMPLES_HEADER_BYTES;
    std::memset(mas, 0, SAMPLES_HEADER_BYTES);
    auto *prefix = reinterpret_cast<mm_mas_prefix *>(mas);
    prefix->size = mm_word(SAMPLES_HEADER_BYTES - MAS_HEAD_AT + count);
    prefix->type = MAS_TYPE_SAMPLE_NDS;
    auto *head = reinterpret_cast<mm_mas_head *>(mas + MAS_HEAD_AT);
    head->sampl_count = 1;
    head->global_volume = 64;
    head->tables[0] = mm_word(MAS_INFO_AT - MAS_HEAD_AT); // the sample's info, from the head
    auto *info = reinterpret_cast<mm_mas_sample_info *>(mas + MAS_INFO_AT);
    info->default_volume = 64;
    info->global_volume = 64;
    info->msl_id = 0xFFFF;
    auto *s = reinterpret_cast<mm_mas_ds_sample *>(mas + MAS_SAMPLE_AT);
    s->length = mm_word(count / 4); // in words: 4 samples of 8 bits
    s->format = MM_SFORMAT_8BIT;
    s->repeat_mode = MM_SREPEAT_OFF;
    s->default_frequency = mm_hword(sampleRate * 1024 / 32768);
    DC_FlushRange(mas, uint32_t(SAMPLES_HEADER_BYTES + count)); // the ARM7 reads main RAM, not the cache
    mm_sound_effect sound{};
    sound.rate = mm_hword(rate);
    sound.handle = 0;
    sound.volume = mm_byte(volume);
    sound.panning = mm_byte(pan);
    sound.sample = mas;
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

void stopMusic()
{
    if (maxmodStarted)
        mmStop();
}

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

void stopJingle()
{
    if (maxmodStarted)
        mmJingleStop();
}

void setJingleVolume(int volume) { mmSetJingleVolume(mm_word(volume)); }

bool jinglePlaying() { return mmJingleActive(); }

// Chip sounds: libnds's sound commands, which BlocksDS' ARM7 program (with Maxmod) also
// handles, writing the channel's registers. Starting one waits for the ARM7's reply (a few
// microseconds); changes are sent without waiting, and only when they differ.
namespace {

struct ChipChannelState
{
    int rate = -1, volume = -1, pan = -1, duty = -1;
};
ChipChannelState chipState[16];

} // namespace

void reserveChipChannels(uint16_t channels) { mmLockChannels(channels); }

void startChipChannel(int channel, bool noise, int rate, int volume, int pan, int duty)
{
    waitForMicrophone(); // its reply comes on the same channel
    if (noise)
        soundPlayNoiseChannel(channel, u16(rate), u8(volume), u8(pan));
    else
        soundPlayPSGChannel(channel, DutyCycle(duty), u16(rate), u8(volume), u8(pan));
    chipState[channel] = {rate, volume, pan, duty};
}

void setChipChannel(int channel, int rate, int volume, int pan, int duty)
{
    ChipChannelState &s = chipState[channel];
    if (rate != s.rate)
        soundSetFreq(channel, u16(rate));
    if (volume != s.volume)
        soundSetVolume(channel, u8(volume));
    if (pan != s.pan)
        soundSetPan(channel, u8(pan));
    if (duty != s.duty)
        soundSetWaveDuty(channel, DutyCycle(duty));
    s = {rate, volume, pan, duty};
}

void stopChipChannel(int channel)
{
    soundKill(channel);
    chipState[channel] = {};
}

} // namespace platform

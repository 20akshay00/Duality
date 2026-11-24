// Sound on the DS: Maxmod (docs/sound.html). The ARM7 program (BlocksDS'
// arm7_maxmod.elf, chosen in duality.mk) plays modules and effects on the 16
// hardware channels; libmm9, here on the ARM9, sends it commands through the FIFO.
// The soundbank is in main RAM (compiled into the program), so "loading" a sound
// only tells Maxmod where it is; it's done once per sound, on first use.

#include "duality/platform/platform.h"

#include "duality/core/assert.h"

#include <maxmod9.h>

namespace {

constexpr int MAX_IDS = 4096; // per kind (sample and module IDs)
bool effectLoaded[MAX_IDS];
bool musicLoaded[MAX_IDS];

} // namespace

namespace platform {

void initAudio(const uint8_t *bank, uint32_t)
{
    mmInitDefaultMem(reinterpret_cast<mm_addr>(const_cast<uint8_t *>(bank)));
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

} // namespace platform

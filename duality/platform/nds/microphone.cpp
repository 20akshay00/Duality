// The microphone on the DS (and the DSi): libnds's soundMicRecord. The ARM7 reads one sample
// per tick of its timer 1 (MIC_RATE a second) into a double buffer in main RAM, and tells the
// ARM9 through the FIFO each time a half is full: micHalfFull runs then, in that interrupt,
// about every 16 ms. It measures the half (input::micLevel) and copies it on to a recording.
//
// The ARM7 writes main RAM behind the ARM9's data cache: each half is invalidated before it's
// read, so the ARM9 doesn't see stale cached bytes (melonDS doesn't emulate the cache: this
// matters on hardware). Hence the alignment: invalidation works in 32-byte lines.

#include "duality/platform/platform.h"

#include "duality/core/input/mic_level.h"

#include <nds/arm9/cache.h>
#include <nds/arm9/sound.h>

#include <cstring>

namespace {

constexpr int HALF = 256; // samples per half: 15.6 ms at 16384 Hz, a frame's worth
alignas(32) int8_t micBuffer[2 * HALF];

bool active = false;
volatile int level = 0;           // the last half's, fx12 raw
int8_t *volatile recordTo = nullptr;
volatile int recordCapacity = 0;
volatile int recorded = 0;

void micHalfFull(void *completed, int length)
{
    const int n = length < HALF ? length : HALF;
    int8_t *samples = static_cast<int8_t *>(completed);
    DC_InvalidateRange(samples, HALF); // (a whole half: whole cache lines)
    level = micLevelOf(samples, n);
    int8_t *to = recordTo;
    if (to)
    {
        const int done = recorded, room = recordCapacity - done;
        const int copy = n < room ? n : room;
        if (copy > 0)
        {
            std::memcpy(to + done, samples, size_t(copy));
            recorded = done + copy;
        }
    }
}

} // namespace

namespace platform {

void setMicActive(bool on)
{
    if (on == active)
        return;
    active = on;
    if (on)
        soundMicRecord(micBuffer, sizeof micBuffer, MicFormat_8Bit, MIC_RATE, micHalfFull);
    else
    {
        soundMicOff();
        level = 0;
    }
}

int micLevelNow() { return active ? level : 0; }

void recordMic(int8_t *to, int capacity)
{
    recordTo = nullptr; // (the interrupt sees no buffer while the rest changes)
    if (!to)
        return; // stopped: micRecorded() keeps the count
    recorded = 0;
    recordCapacity = capacity;
    recordTo = to;
}

int micRecorded() { return recorded; }

} // namespace platform

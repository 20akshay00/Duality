// The microphone on the DS (and the DSi), by libnds's ARM7 code. The ARM7 reads one sample
// per tick of its timer 1 (MIC_RATE a second) into a double buffer in main RAM, and tells the
// ARM9 through the FIFO each time a half is full: micHalfFull runs then, in that interrupt,
// about every 16 ms. It measures the half (input::micLevel) and copies it on to a recording.
//
// The ARM7 writes main RAM behind the ARM9's data cache: each half is invalidated before it's
// read, so the ARM9 doesn't see stale cached bytes (melonDS doesn't emulate the cache: this
// matters on hardware). Hence the alignment: invalidation works in 32-byte lines.
//
// The requests are sent here, not by libnds's soundMicRecord, because that waits for the ARM7's reply. On a
// DSi the ARM7 powers the audio codec up first and then waits 320 ms in a loop, with its interrupts off
// (libnds, micSetAmp_TWL), and the game stood still for as long. Now the game goes on, and the reply is
// taken on a later frame. Until then whatever needs the ARM7 waits or is late: the stylus, X and Y, sounds that
// start, the card (micStarting() makes the streamed music hold off).
//
// The wait comes only with a codec that was off, so where the first start was slow the microphone is never
// turned off again. It idles at the lowest rate instead: sampling costs the ARM7 about 60 us a sample there,
// half its time at MIC_RATE and 3% at IDLE_RATE.

#include "duality/platform/nds/microphone.h"
#include "duality/platform/platform.h"

#include "duality/core/debug.h"
#include "duality/core/input/mic_level.h"

#include <nds/arm9/cache.h>
#include <nds/arm9/sound.h>
#include <nds/fifocommon.h>
#include <nds/fifomessages.h>

#include <cstring>

namespace {

constexpr int HALF = 128; // samples per half: 15.6 ms at 8192 Hz, a frame's worth
alignas(32) int8_t micBuffer[2 * HALF];

constexpr int IDLE_RATE = 512; // the ARM7's timer goes no slower
constexpr uint32_t SLOW_START_MICROS = 100000; // a DS replies within a frame

bool active = false;          // the game listens
int rate = 0;                 // asked of the ARM7; 0: off
bool replyDue = false;        // the ARM7 hasn't answered yet; meanwhile the channel's mutex is held
uint32_t askedAt = 0;         // platform::ticks
bool slowStart = false;       // this console's codec takes long to power up: leave it on
volatile int level = 0;           // the last half's, fx12 raw
int8_t *volatile recordTo = nullptr;
volatile int recordCapacity = 0;
volatile int recorded = 0;

void micHalfFull(void *completed, int length)
{
    if (!active)
        return; // idling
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

// The ARM7's messages on the sound channel: only the microphone's full halves.
void soundMessage(int bytes, void *)
{
    FifoMessage message;
    fifoGetDatamsg(FIFO_SOUND, bytes, reinterpret_cast<u8 *>(&message));
    if (message.type == MIC_BUFFER_FULL_MESSAGE)
        micHalfFull(message.MicBufferFull.buffer, int(message.MicBufferFull.length));
}

void askForRate(int wanted)
{
    rate = wanted;
    if (wanted == 0)
    {
        soundMicOff(); // no reply
        return;
    }
    fifoSetDatamsgHandler(FIFO_SOUND, soundMessage, nullptr);
    fifoMutexAcquire(FIFO_SOUND); // until the reply: another call would take it for its own
    FifoMessage message;
    std::memset(&message, 0, sizeof message);
    message.type = MIC_RECORD_MESSAGE;
    message.MicRecord.buffer = micBuffer;
    message.MicRecord.bufferLength = sizeof micBuffer;
    message.MicRecord.freq = u16(wanted);
    message.MicRecord.format = MicFormat_8Bit;
    replyDue = true;
    askedAt = platform::ticks();
    fifoSendDatamsg(FIFO_SOUND, sizeof message, reinterpret_cast<u8 *>(&message));
}

void takeReply()
{
    fifoGetValue32(FIFO_SOUND);
    fifoMutexRelease(FIFO_SOUND);
    replyDue = false;
    const uint32_t took = platform::ticksToMicros(platform::ticks() - askedAt);
    if (took < SLOW_START_MICROS)
        return;
    slowStart = true;
    debug::log("microphone: started after %u ms", unsigned(took / 1000));
}

} // namespace

namespace platform {

// Called every frame, so a change that comes while a reply is due is asked for once it is there.
void setMicActive(bool on)
{
    if (!on)
        level = 0;
    active = on;
    if (replyDue && fifoCheckValue32(FIFO_SOUND))
        takeReply();
    const int wanted = on ? MIC_RATE : slowStart ? IDLE_RATE : 0;
    // (Never listened yet: `rate` is 0 and stays so.)
    if (!replyDue && wanted != rate && (on || rate != 0))
        askForRate(wanted);
}

bool micStarting() { return replyDue; }

void waitForMicrophone()
{
    if (!replyDue)
        return;
    fifoWaitValue32(FIFO_SOUND);
    takeReply();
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

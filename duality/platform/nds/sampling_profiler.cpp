#include "duality/platform/nds/sampling_profiler.h"

#include "duality/core/assert.h"
#include "duality/platform/platform.h"

#include <nds.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// From the linker script: where the code in main RAM ends, and the top of the interrupts' stack.
extern "C" char __text_end[], __sp_irq[];

namespace {

// Main RAM's code and the ITCM's (libnds has macros named ITCM_...).
// Main RAM's code and the ITCM's (libnds has macros named ITCM_...).
constexpr uint32_t MAIN_CODE = 0x02000000, FAST_CODE = 0x01FF0000, FAST_CODE_BYTES = 32 * 1024;
constexpr int PERIOD = 8009; // bus ticks between samples: a prime, so that they don't keep step with a loop

uint16_t *mainCounts = nullptr; // one for each 4 bytes of code in main RAM
uint32_t mainCount = 0;
uint16_t itcmCounts[FAST_CODE_BYTES / 4];
uint32_t elsewhere = 0; // the BIOS: mostly the wait for VBlank

// The file's start; tools/ds_profile.py reads it.
struct Header
{
    char magic[16];
    uint32_t period, frames, elsewhere, itcmCount, mainCount;
};

void sample()
{
    // The BIOS's interrupt entry pushes r0-r3, r12 and the return address, which is the interrupted
    // instruction's plus 4, onto an empty stack.
    const uint32_t pc = *reinterpret_cast<const uint32_t *>(reinterpret_cast<uintptr_t>(__sp_irq) - 4) - 4;
    if (pc - MAIN_CODE < mainCount * 4)
        mainCounts[(pc - MAIN_CODE) / 4]++;
    else if (pc - FAST_CODE < FAST_CODE_BYTES)
        itcmCounts[(pc - FAST_CODE) / 4]++;
    else
        elsewhere++;
}

} // namespace

void sampling_profiler::start()
{
    mainCount = (uint32_t(reinterpret_cast<uintptr_t>(__text_end)) - MAIN_CODE) / 4;
    mainCounts = static_cast<uint16_t *>(std::calloc(mainCount, sizeof(uint16_t)));
    DL_ASSERT(mainCounts, "PROFILE: no room for %u KB of counters", unsigned(mainCount / 512));
    timerStart(3, ClockDivider_1, uint16_t(65536 - PERIOD), sample);
}

const char *sampling_profiler::finish(int frames)
{
    timerStop(3);
    char path[48];
    std::snprintf(path, sizeof path, "%sduality_profile.bin", platform::cardRoot());
    std::FILE *f = *platform::cardRoot() ? std::fopen(path, "wb") : nullptr;
    if (!f)
        return "profile: no card to write to";
    Header header{{}, uint32_t(PERIOD), uint32_t(frames), elsewhere, FAST_CODE_BYTES / 4, mainCount};
    std::memcpy(header.magic, "DL DS PROFILE 01", sizeof header.magic);
    bool ok = std::fwrite(&header, sizeof header, 1, f) == 1;
    ok &= std::fwrite(itcmCounts, sizeof itcmCounts, 1, f) == 1;
    ok &= std::fwrite(mainCounts, sizeof(uint16_t), mainCount, f) == mainCount;
    ok &= std::fclose(f) == 0;
    return ok ? "duality_profile.bin written" : "profile: writing failed";
}

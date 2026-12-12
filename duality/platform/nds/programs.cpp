// Starting another program on the DS / DSi (platform.h, startProgram; os.h, os::startProgram).
//
// The loader TWiLight Menu++ left in RAM does the work (remote/resident_loader.h): it was kept at
// start-up (platform.cpp, init), and here it is pointed at the file and entered. Builds without it
// (no START_PROGRAMS, no debug link) keep no loader and refuse.

#include "duality/platform/platform.h"
#include "duality/platform/unlaunch_autoload.h"

#include <nds.h>

#include <cstring>

#if defined(DL_LINK) || defined(DL_START_PROGRAMS)
#include "duality/platform/nds/remote/resident_loader.h"

#include <fat.h>

#include <cstdio>
#endif

namespace platform {

const char *startProgram(const char *path)
{
#if defined(DL_LINK) || defined(DL_START_PROGRAMS)
    if (!storageAvailable())
        return "no SD card";
    // The loader wants the full path ("sd:/apps/x.nds"): it finds the file by it, and passes it
    // on as the program's argv[0].
    char full[256];
    const int n = std::snprintf(full, sizeof full, "%s%s", fatGetDefaultDrive(), path);
    if (n <= 0 || n >= int(sizeof full))
        return "path too long";
    return remote::startThroughResidentLoader(full, nullptr);
#else
    (void)path;
    return "built without START_PROGRAMS := 1";
#endif
}

const char *rebootWithAutoload(const uint8_t *block)
{
    if (!isDSiMode())
        return "only a DSi restarts into another program";
    // Our CRC is checked on the PC (tests); the BIOS's is what Unlaunch's matches.
    const uint16_t stored = uint16_t(block[0x0E] | block[0x0F] << 8);
    if (swiCRC16(0xFFFF, block + UNLAUNCH_CRC_START, UNLAUNCH_CRC_LENGTH) != stored)
        return "the autoload block's CRC differs from the BIOS's";
    std::memcpy(reinterpret_cast<void *>(UNLAUNCH_AUTOLOAD_ADDRESS), block, UNLAUNCH_AUTOLOAD_SIZE);
    // Everything for the next program (this block, flags at 0x02000000) must be in RAM, not in
    // the data cache, before the reset.
    DC_FlushAll();
    // The ARM7 writes the power-management chip: warm boot (register 0x70), then reset (0x11).
    systemReboot();
    for (int frame = 0; frame < 60; frame++)
        swiWaitForVBlank();
    return "the console did not restart";
}

} // namespace platform

// Starting another program on the DS / DSi (platform.h, startProgram; os.h, os::startProgram).
//
// The loader TWiLight Menu++ left in RAM does the work (dsi_link/resident_loader.h): it was kept at
// start-up (platform.cpp, init), and here it is pointed at the file and entered. Builds without it
// (no START_PROGRAMS, no debug link) keep no loader and refuse.

#include "duality/platform/camera.h"
#include "duality/platform/platform.h"
#include "duality/platform/unlaunch_autoload.h"
#include "duality/platform/dsi_launcher_param.h"

#if defined(DL_DSI_SYSTEM)
#include "duality/platform/nds/arm7/dsi_system_fifo.h"
#endif
#if defined(DL_DSI_SYSTEM) && defined(DL_LINK)
#include "duality/platform/nds/dsi_link/debug_link.h"
#endif

#include <nds.h>

#include <cstring>

#if defined(DL_LINK) || defined(DL_START_PROGRAMS)
#include "duality/platform/nds/dsi_link/resident_loader.h"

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
    return dsi_link::startThroughResidentLoader(full, nullptr);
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
    stopCamera();
    // The ARM7 writes the power-management chip: warm boot (register 0x70), then reset (0x11).
    systemReboot();
    for (int frame = 0; frame < 60; frame++)
        swiWaitForVBlank();
    return "the console did not restart";
}

// The DSi's system controls, through duality's own ARM7 program (arm7/dsi_system_arm7.c). Builds
// without DSI_SYSTEM run BlocksDS' prebuilt one, which would ignore the requests.
#if defined(DL_DSI_SYSTEM)
namespace {

// Sends `request` and waits for the ARM7's reply, which its FIFO interrupt sends at once (a few
// I2C bytes, well under a millisecond). The cap only guards against a missing handler.
bool askArm7(u32 request, u32 &reply)
{
    fifoSendValue32(DL_FIFO_DSI_SYSTEM, request);
    for (int frame = 0; frame < 10; frame++)
    {
        if (fifoCheckValue32(DL_FIFO_DSI_SYSTEM))
        {
            reply = fifoGetValue32(DL_FIFO_DSI_SYSTEM);
            return true;
        }
        swiWaitForVBlank();
    }
    return false;
}

} // namespace
#endif

const char *rebootWithLauncherParam(const uint8_t *block)
{
#if defined(DL_DSI_SYSTEM)
    if (!isDSiMode())
        return "only a DSi has System Settings";
    const uint16_t stored = uint16_t(block[0x06] | block[0x07] << 8);
    if (swiCRC16(0xFFFF, block + DSI_LAUNCHER_PARAM_CRC_START, DSI_LAUNCHER_PARAM_CRC_LENGTH) != stored)
        return "the warm-boot block's CRC differs from the BIOS's";
    std::memcpy(reinterpret_cast<void *>(DSI_LAUNCHER_PARAM_ADDRESS), block, DSI_LAUNCHER_PARAM_SIZE);
    DC_FlushAll(); // the block must be in RAM, not in the data cache, before the reset
    stopCamera();
    fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_RESET_WARM);
    for (int frame = 0; frame < 60; frame++)
        swiWaitForVBlank();
    return "the console did not restart";
#else
    (void)block;
    return "built without DSI_SYSTEM := 1";
#endif
}

const char *readWirelessOn(bool &on)
{
#if defined(DL_DSI_SYSTEM)
    if (!isDSiMode())
        return "only a DSi has a wireless switch";
    u32 reply = 0;
    if (!askArm7(DL_DSI_READ_WIRELESS, reply))
        return "the ARM7 did not answer";
    if (reply == DL_DSI_NOT_A_DSI)
        return "only a DSi has a wireless switch";
    on = reply == 0x13;
    return nullptr;
#else
    (void)on;
    return "built without DSI_SYSTEM := 1";
#endif
}

const char *setWirelessOn(bool on)
{
#if defined(DL_DSI_SYSTEM)
    if (!isDSiMode())
        return "only a DSi has a wireless switch";
    u32 reply = 0;
    if (!askArm7(on ? DL_DSI_WIRELESS_ON : DL_DSI_WIRELESS_OFF, reply))
        return "the ARM7 did not answer";
    return nullptr;
#else
    (void)on;
    return "built without DSI_SYSTEM := 1";
#endif
}

// The DSi's power button. Our ARM7 sends one message on a press and holds the reset until
// powerButtonHandled answers (or its time limit, arm7/dsi_system_arm7.c). Builds without
// DSI_SYSTEM run BlocksDS' ARM7, which resets at once: nothing ever arrives.
bool powerPressedNow() // pollInput, platform.cpp
{
#if defined(DL_DSI_SYSTEM)
    // The ARM7 takes the button over only when asked: a debug build asks once its link has joined
    // Wi-Fi (the handler kept Wi-Fi from joining, arm7/dsi_system_arm7.c); until then a press resets
    // at once, as before. A release build asks on the first frame.
    static bool taken = false;
#if defined(DL_LINK)
    const bool mayTake = debug_link::wifiJoined();
#else
    const bool mayTake = true;
#endif
    if (!taken && mayTake && isDSiMode())
    {
        fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_TAKE_POWER_BUTTON);
        taken = true;
    }
    static bool pressed = false; // stays true: RawInput holds the state, not the edge
    if (fifoCheckValue32(DL_FIFO_POWER_BUTTON))
    {
        fifoGetValue32(DL_FIFO_POWER_BUTTON); // which press: the ARM7 acts on it, the game needn't know
        pressed = true;
    }
    return pressed;
#else
    return false;
#endif
}

void powerButtonHandled()
{
#if defined(DL_DSI_SYSTEM)
    fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_POWER_SAVED);
#endif
}

} // namespace platform

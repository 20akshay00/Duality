// The ARM7's half of the DSi's system controls (os::setWirelessOn, os::startSystemSettings, the
// power button). Built only with DSI_SYSTEM := 1 (duality.mk), into duality's own ARM7 program
// (third_party/blocksds_arm7/main.c), because BlocksDS' prebuilt one can't reach the DSi's
// power-management chip (I2C_PM, its MCU): its I2C commands address the cameras.
//
// The register writes follow TWiLight Menu++'s ARM7 programs:
// - Wi-Fi: MCU register 0x30 (0x13 on, 0x12 off) and SCFG_WL bit 0 (title/arm7/source/main.c:338-346).
// - Warm reset: MCU 0x12 |= 1, 0x70 = 1 (warm boot), 0x11 = 1 (reset)
//   (romsel_dsimenutheme/arm7/source/main.c:67-79). The DSi's menu then reads the CNLT block the
//   ARM9 left at 0x02000300.

#include <nds.h>

#include "duality/platform/nds/arm7/dsi_system_fifo.h"

// --- The power button (docs/console-plan.md, C2) ---------------------------------------------
//
// libnds' own I2C handler (i2cIRQHandler, installed by irqInit in DSi mode) acts on a press at
// once: MCU register 0x10 bit 0 (a short press) calls the setPowerButtonCB callback or reboots,
// bit 1 (held) powers off. Ours replaces it: it tells the ARM9, which runs every node's
// onPowerButton() (a game saves there) and answers DL_DSI_POWER_SAVED; only then does the ARM7
// act. If the ARM9 never answers (a crash, a loop), the time limit acts anyway.
//
// The ARM9 asks for the handler (DL_DSI_TAKE_POWER_BUTTON) rather than it going in at start-up:
// installed at start-up, Wi-Fi never joined on the DSi (2026-12-22, three runs; the same build
// without it joined in 9 s; installed after Wi-Fi had joined, both worked). Why is not known: the
// handler only reads the register libnds' own one reads. So a debug build asks once its link has
// joined Wi-Fi, and a release build (no Wi-Fi) at once.

// 3 s: only for an ARM9 that never answers. Measured on a DSi (console-plan.md, C2 step 4): after a
// tap the MCU waits for us; after a held press it cuts power 3.3 s after bit 1 whatever we do. A save
// takes about 20 ms.
#define POWER_WAIT_FRAMES 180

static volatile u8 powerPress;     // DlPowerPress, 0 for none; a held press outranks a short one
static volatile bool powerSaved;   // the ARM9 answered
static int powerWaitFrames;

static void powerButtonInterrupt(void)
{
    // Reading register 0x10 clears it (as libnds' handler relies on).
    const u8 flags = i2cReadRegister(I2C_PM, I2CREGPM_PWRIF);
    const u8 press = (flags & 2) ? DL_POWER_OFF : (flags & 1) ? DL_POWER_RESET : 0;
    if (press <= powerPress)
        return;
    const bool first = powerPress == 0;
    powerPress = press;
    if (first)
        fifoSendValue32(DL_FIFO_POWER_BUTTON, press);
}

bool dlPowerButtonFrame(void)
{
    if (powerPress == 0)
        return false;
    if (!powerSaved && ++powerWaitFrames < POWER_WAIT_FRAMES)
        return false;
    if (powerPress == DL_POWER_OFF)
    {
        systemShutDown();
        while (1)
            ; // the power goes
    }
    return true; // a short press: main() returns, and _exit goes back to the loader or restarts
}

// Runs in the FIFO interrupt, so the ARM9's busy wait for the reply is short. libnds' own
// handlers read the battery over the same I2C bus, so each transfer runs with interrupts off.
static void dsiSystemRequest(u32 request, void *userdata)
{
    (void)userdata;
    if (!isDSiMode())
    {
        if (request == DL_DSI_READ_WIRELESS)
            fifoSendValue32(DL_FIFO_DSI_SYSTEM, DL_DSI_NOT_A_DSI);
        return;
    }
    int ime = enterCriticalSection();
    switch (request)
    {
    case DL_DSI_READ_WIRELESS:
    {
        u8 value = i2cReadRegister(I2C_PM, I2CREGPM_WIFILED);
        leaveCriticalSection(ime);
        fifoSendValue32(DL_FIFO_DSI_SYSTEM, value);
        return;
    }
    case DL_DSI_WIRELESS_ON:
    case DL_DSI_WIRELESS_OFF:
    {
        const bool on = request == DL_DSI_WIRELESS_ON;
        i2cWriteRegister(I2C_PM, I2CREGPM_WIFILED, on ? 0x13 : 0x12);
        if (on)
            REG_SCFG_WL |= SCFG_WL_OFFB;
        else
            REG_SCFG_WL &= ~SCFG_WL_OFFB;
        leaveCriticalSection(ime);
        fifoSendValue32(DL_FIFO_DSI_SYSTEM, 0);
        return;
    }
    case DL_DSI_RESET_WARM:
        i2cWriteRegister(I2C_PM, I2CREGPM_MMCPWR, i2cReadRegister(I2C_PM, I2CREGPM_MMCPWR) | 1);
        i2cWriteRegister(I2C_PM, I2CREGPM_RESETFLAG, 0x01);
        i2cWriteRegister(I2C_PM, I2CREGPM_PWRCNT, 0x01);
        while (1)
            ; // the reset comes
    case DL_DSI_POWER_SAVED:
        powerSaved = true;
        leaveCriticalSection(ime);
        return;
    case DL_DSI_TAKE_POWER_BUTTON:
        irqSetAUX(IRQ_I2C, powerButtonInterrupt); // after irqInit(): takes libnds' handler's place
        leaveCriticalSection(ime);
        return;
    default:
        leaveCriticalSection(ime);
        return;
    }
}

void dlInstallDsiSystemFifo(void)
{
    fifoSetValue32Handler(DL_FIFO_DSI_SYSTEM, dsiSystemRequest, 0);
}

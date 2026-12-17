// The ARM7's half of the DSi's system controls (os::setWirelessOn, os::startSystemSettings).
// Built only with DSI_SYSTEM := 1 (duality.mk), into duality's own ARM7 program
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
    default:
        leaveCriticalSection(ime);
        return;
    }
}

void dlInstallDsiSystemFifo(void)
{
    fifoSetValue32Handler(DL_FIFO_DSI_SYSTEM, dsiSystemRequest, 0);
}

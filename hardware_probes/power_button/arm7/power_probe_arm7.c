// The probe's half on the ARM7, linked with third_party/blocksds_arm7/main.c in place of
// duality/platform/nds/arm7/dsi_system_arm7.c. It replaces libnds' I2C handler (which resets or
// powers off at once) with one that sends the ARM9 MCU register 0x10's raw value on every
// interrupt and does nothing else: whatever happens to the power afterwards is the chip's doing.

#include <nds.h>

#define PROBE_FIFO FIFO_USER_07

static void probeI2cInterrupt(void)
{
    const u8 flags = i2cReadRegister(I2C_PM, I2CREGPM_PWRIF); // the read clears it
    fifoSendValue32(PROBE_FIFO, flags);
}

void dlInstallDsiSystemFifo(void)
{
    if (isDSiMode())
        irqSetAUX(IRQ_I2C, probeI2cInterrupt); // after irqInit(): takes libnds' handler's place
}

bool dlPowerButtonFrame(void)
{
    return false; // never: the ARM7 leaves the reset and the power-off to the chip
}

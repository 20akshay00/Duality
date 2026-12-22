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

// The ARM9 asks for the handler once Wi-Fi has joined (any value on PROBE_FIFO). With the handler
// installed at start-up, Wi-Fi stayed "joining" on the DSi (2026-12-22); installing it later tests
// whether the handler was why.
static void installRequest(u32 value, void *userdata)
{
    (void)value;
    (void)userdata;
    if (isDSiMode())
        irqSetAUX(IRQ_I2C, probeI2cInterrupt); // after irqInit(): takes libnds' handler's place
}

void dlInstallDsiSystemFifo(void)
{
    fifoSetValue32Handler(PROBE_FIFO, installRequest, 0);
}

bool dlPowerButtonFrame(void)
{
    return false; // never: the ARM7 leaves the reset and the power-off to the chip
}

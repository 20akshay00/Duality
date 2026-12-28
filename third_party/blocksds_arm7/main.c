// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2005 Michael Noland (joat)
// Copyright (C) 2005 Jason Rogers (Dovoto)
// Copyright (C) 2005-2015 Dave Murphy (WinterMute)
// Copyright (C) 2023 Antonio Niño Díaz

// Default ARM7 core
//
// Altered for duality (README.md): Maxmod always, dswifi with USE_DSWIFI, the libxm7 and
// DEBUG_LIBS branches removed, and three added calls, dlInstallDsiSystemFifo() and, in the main
// loop, dlPowerButtonFrame() and (with DL_LOCAL_PLAY) dlKeepRadioAwake().

#include <nds.h>

#if defined(USE_DSWIFI)
#include <dswifi7.h>
#endif

#include <maxmod7.h>

void dlInstallDsiSystemFifo(void); // duality/platform/nds/arm7/dsi_system_arm7.c
bool dlPowerButtonFrame(void);     // the same file: true when a short press of the power button is due
#if defined(DL_LOCAL_PLAY)
void dlKeepRadioAwake(void); // duality/platform/nds/arm7/radio_awake_arm7.c
#endif

volatile bool exit_loop = false;

void power_button_callback(void)
{
    exit_loop = true;
}

void vblank_handler(void)
{
    inputGetAndSend();
}

int main(void)
{
    // Initialize sound hardware
    // Required for some functions within libnds
    enableSound();

    // Read user information from the firmware (name, birthday, etc)
    readUserSettings();

    // Stop LED blinking
    ledBlink(0);

    // Using the calibration values read from the firmware with
    // readUserSettings(), calculate some internal values to convert raw
    // coordinates into screen coordinates.
    touchInit();

    irqInit();
    fifoInit();

    // The clock that libnds's tasks run by (the time of day, dswifi's updates).
    systemCounterSetup();

#if defined(USE_DSWIFI)
    installWifiFIFO();
#endif

    // Required for some functions within libnds
    installSoundFIFO();

    installSystemFIFO(); // Sleep mode, storage, firmware...
    if (isDSiMode())
        installCameraFIFO();

    // Initialize Maxmod. It uses timer 0 internally.
    mmInstall(FIFO_MAXMOD);

    dlInstallDsiSystemFifo();

    // This sets a callback that is called when the power button in a DSi
    // console is pressed. It has no effect in a DS.
    setPowerButtonCB(power_button_callback);

    // Read current date from the RTC and setup an interrupt to update the time
    // regularly. The interrupt simply adds one second every time, it doesn't
    // read the date. Reading the RTC is very slow, so it's a bad idea to do it
    // frequently.
    initClockIRQSystemTask();

    // Now that the FIFO is setup we can start sending input data to the ARM9.
    irqSet(IRQ_VBLANK, vblank_handler);
    irqEnable(IRQ_VBLANK);

    while (!exit_loop)
    {
        const uint16_t key_mask = KEY_SELECT | KEY_START | KEY_L | KEY_R;
        uint16_t keys_pressed = ~REG_KEYINPUT;

        if ((keys_pressed & key_mask) == key_mask)
            exit_loop = true;

        if (dlPowerButtonFrame())
            exit_loop = true;

#if defined(DL_LOCAL_PLAY)
        dlKeepRadioAwake();
#endif

        cothread_yield_irq(IRQ_VBLANK);
    }

    return 0;
}

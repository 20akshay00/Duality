// The messages between the ARM9 and duality's own ARM7 program for the DSi's system controls
// (os::setWirelessOn, os::startSystemSettings, the power button). Plain C: the ARM7's
// dsi_system_arm7.c includes it. Used only with DSI_SYSTEM := 1 (set by CONSOLE := DSi too;
// duality.mk), which swaps BlocksDS' ARM7 program for duality's.
#pragma once

// The ARM9's requests, and the ARM7's replies to them.
#define DL_FIFO_DSI_SYSTEM FIFO_USER_08

enum DlDsiSystemRequest
{
    DL_DSI_READ_WIRELESS = 1, // reply: MCU register 0x30 (0x13 on, 0x12 off), or DL_DSI_NOT_A_DSI
    DL_DSI_WIRELESS_ON = 2,   // reply: 0
    DL_DSI_WIRELESS_OFF = 3,  // reply: 0
    DL_DSI_RESET_WARM = 4,    // no reply: the console restarts (the ARM9 left a CNLT block)
    DL_DSI_POWER_SAVED = 5,   // no reply: the game has had its onPowerButton(); go on with the press
    DL_DSI_TAKE_POWER_BUTTON = 6, // no reply: install the power button's handler (in place of libnds')
};

#define DL_DSI_NOT_A_DSI 0x100

// The ARM7's own message: the power button was pressed. A separate channel, so it can't arrive
// while the ARM9 waits for a reply on DL_FIFO_DSI_SYSTEM. The value says which press.
#define DL_FIFO_POWER_BUTTON FIFO_USER_07

enum DlPowerPress
{
    DL_POWER_RESET = 1, // a short press: back to the loader, or the console restarts
    DL_POWER_OFF = 2,   // held: the console turns off
};

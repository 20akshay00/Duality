// The requests the ARM9 sends the ARM7 for the DSi's system controls (os::setWirelessOn,
// os::startSystemSettings), on one FIFO channel. Plain C: the ARM7's dsi_system_arm7.c includes it.
// Used only with DSI_SYSTEM := 1 (duality.mk), which swaps BlocksDS' ARM7 program for duality's.
#pragma once

#define DL_FIFO_DSI_SYSTEM FIFO_USER_08

enum DlDsiSystemRequest
{
    DL_DSI_READ_WIRELESS = 1, // reply: MCU register 0x30 (0x13 on, 0x12 off), or DL_DSI_NOT_A_DSI
    DL_DSI_WIRELESS_ON = 2,   // reply: 0
    DL_DSI_WIRELESS_OFF = 3,  // reply: 0
    DL_DSI_RESET_WARM = 4,    // no reply: the console restarts (the ARM9 left a CNLT block)
};

#define DL_DSI_NOT_A_DSI 0x100

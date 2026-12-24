// Keeps the radio on during local wireless play. Built only into the ARM7 program of a game with a
// LocalSession (DL_LOCAL_PLAY; duality.mk).
//
// The Wi-Fi hardware can put itself to sleep some time after each beacon: when the counter
// W_BEACONCOUNT2 runs out, unless bit 1 of W_POWER_TX is set. dswifi (0.4.2) clears that bit when it
// starts the radio and never wakes it again. Each beacon sets the counter to 0xFFFF and each frame the
// host sends adds to it, so a frame sent within about 16 ms of a beacon wraps it round to almost 0:
// the host's radio slept for good as someone joined, in about 1 try of 4 (melonDS, 2026-12-24).

#include <nds.h>

#define W_POWER_TX (*(volatile u16 *)0x04808038)
#define W_POWER_TX_NO_AUTO_SLEEP 2

// Every VBlank: dswifi clears the bit each time it starts the radio.
void dlKeepRadioAwake(void)
{
    if ((REG_POWERCNT & POWER_WIFI) && !(W_POWER_TX & W_POWER_TX_NO_AUTO_SLEEP))
        W_POWER_TX |= W_POWER_TX_NO_AUTO_SLEEP;
}

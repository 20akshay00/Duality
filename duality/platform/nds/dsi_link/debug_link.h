// The link inside a debug build (DEBUG=1 sets DL_LINK; docs/learning/remote-run.html, step R3). The DS
// platform layer calls these; release builds have none of it (no Wi-Fi code, no cost).
//
//   - debug::log lines, panics and once-a-second frame figures go to the PC that watches;
//   - the next build the PC sends replaces the running game (saved, then started through the
//     loader TWiLight left in RAM, like dlreceive does);
//   - quitting (the power button, or L+R+START+SELECT, which the stock ARM7 program watches;
//     libnds's FIFO thread calls exit()) returns to dlreceive when dlreceive
//     started this build: dlreceive passes "--return-to=<its path>" and the loader is pointed back at
//     it at start (RAM only; nothing is written to NAND or the SD card for it).

#pragma once

#include <cstdint>

namespace debug_link {

// First thing in platform::init: keeps the loader, mounts the SD card, starts Wi-Fi (in the
// background: the game starts at once).
void start();

// Once a frame, just before waiting for VBlank: the network's work and a
// received build's start (which doesn't return).
void beforeVBlank();

// True once Wi-Fi has joined and the link listens. The DSi's power button waits for it
// (programs.cpp, powerPressedNow).
bool wifiJoined();

// Waits for the next VBlank while letting the Wi-Fi thread run (swiWaitForVBlank halts the CPU
// without switching threads, so the IP stack would starve).
void waitForVBlank();

// One second's figures from the frame watch (app.cpp), with the last 3D picture's counts.
void reportSecond(int frames, int dropped, uint32_t meanMicros, uint32_t slowestMicros,
                  int polygons, int vertices);

// After the crash screen is drawn: tells the PC, then keeps the link running, so the next build
// still arrives and quitting still works. Never returns.
[[noreturn]] void afterPanic(const char *message, const char *file, int line);

} // namespace debug_link

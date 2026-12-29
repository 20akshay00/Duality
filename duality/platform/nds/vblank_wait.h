// How the display waits for VBlank (platform.cpp). swiWaitForVBlank halts the CPU without letting other
// threads run, and dswifi does its work in a thread: while a radio is on, the wait must yield instead.
// A pointer, so a game without wireless is linked without any of it. Debug builds (DL_LINK) always yield
// (dsi_link/debug_link.h).

#pragma once

namespace platform {

extern void (*waitForVBlank)(); // swiWaitForVBlank unless a radio replaces it

} // namespace platform

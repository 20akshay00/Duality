// The sampling profiler of a `build PROFILE=1 REPLAY=FILE` ROM: which code the ARM9 spends a replay in.
//
// A timer interrupts about 4,200 times a second and counts the instruction it interrupted. At the replay's
// end the counts go to the card as duality_profile.bin, and tools/ds_profile.py adds them up by function,
// with the ROM's ELF beside it. That finds costs nobody thought to time: FrameWatch's stages only say which
// part of the frame is slow.
//
// Only the replay's generated file names these (duality.mk), so the linker drops them from every other ROM.
// Not in debug builds, nor during local wireless play: the link's work would be measured with the game's.

#pragma once

namespace sampling_profiler {

// Takes about 2 bytes of heap for every 4 of code (280 KB in the wizard).
void start();
// Stops and writes the file, for a replay of `frames` frames. Returns what happened, to show.
const char *finish(int frames);

} // namespace sampling_profiler

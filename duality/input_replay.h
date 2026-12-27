// A replay on the DS: `build REPLAY=FILE` compiles an input script (core/input/input_script.h) into a
// ROM of its own, build/ds-replay/NAME.nds. It plays from the first frame in place of the buttons, logs
// every second's frame times and at the end the worst second, which the overlay then keeps showing
// (app::playReplay). For measuring the console's frame rate on the same play each time, in melonDS or on a
// DSi, without anyone pressing buttons or reading numbers mid-play. The PC host plays the same scripts
// with --input; `run pc --record FILE` writes one.
//
// The build's generated replay.cpp calls startReplay while the program starts; nothing of this is in a
// ROM built without REPLAY (the linker drops it).

#pragma once

// Reads the script; its first frame panics if the script has a mistake, or closes the lid (a DS
// would sleep with nothing to open it). Always true (for the generated file's static initializer).
bool startReplay(const char *scriptText, const char *name);

// `build PROFILE=1 REPLAY=FILE`: the generated file then hands over the sampling profiler
// (platform/nds/sampling_profiler.h), to run from the replay's first frame to its last. Always true.
bool profileReplay(void (*start)(), const char *(*finish)(int frames));

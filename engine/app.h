// The frame loop. The engine owns it; the game supplies a root node.
//
// Each frame:
//   input  ->  tree.process()  ->  tree.updateTransforms()  ->  wait for VBlank, present
//
// Timing model: one update per display frame, locked to VBlank (59.83 Hz).
// There is no dt: speeds are per frame. If a frame overruns, the game slows
// down for that frame rather than skipping ahead, which keeps it deterministic.

#pragma once

#include "engine/scene/scene_tree.h"

#include <cstdint>

namespace app {

[[noreturn]] void run(Node &root); // never returns

SceneTree &tree();

uint32_t frameCount(); // frames since run() started
int cpuPercent();      // share of the last frame spent before presenting

} // namespace app

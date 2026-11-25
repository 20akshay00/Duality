// The frame loop. The engine owns it; the game supplies a root node.
//
// Each frame:
//   input -> tree.process() -> tree.propagate() -> renderer -> present (wait for VBlank, copy)
//
// Timing model: one update per display frame, locked to VBlank (59.83 Hz).
// There is no dt: speeds are per frame. If a frame overruns, the game slows
// down for that frame rather than skipping ahead, which keeps it deterministic.

#pragma once

#include "duality/nodes/tree/renderer.h"
#include "duality/nodes/tree/scene_tree.h"

#include <cstdint>

namespace app {

[[noreturn]] void run(Node &root);            // a root built in code; never returns
[[noreturn]] void run(const char *sceneName); // a scene from data (scene_data.h); never returns

SceneTree &tree();
const RenderStats &renderStats(); // as of the last frame

uint32_t frameCount(); // frames since run() started
int cpuPercent();      // share of the last frame spent before presenting

} // namespace app

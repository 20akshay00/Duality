// The PC host's tooling, hooked into the PC platform (platform/pc/pc_tool_hooks.h): the
// resource monitor (F4, monitor/), scene files watched and reloaded (F5, scene_files.h) with
// their problems drawn over the game, collision shapes (F2, collision_shape_overlay.h) and the
// monitor's selected sprites outlined. PC only; the DS build, the converter and the tests skip
// this folder.

#pragma once

class EffectLog;

namespace pc_tools {

// Fills in pcToolHooks(); the PC host's main.cpp calls it before the app starts.
void install();

// Every sound effect the game asked for, with its length (the monitor's Audio panel).
const EffectLog &effectLog();

} // namespace pc_tools

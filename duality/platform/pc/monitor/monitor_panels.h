// The resource monitor's panels: one tab per resource, drawn with Dear ImGui from a
// ResourceSnapshot. PC only.
//
//   Overview  every counter: now, highest since the scene started, capacity
//   Sprites   each screen's OAM entries and the node each was built from
//   VRAM      each screen's three tile pools as maps of blocks, and their owners
//   Palettes  each screen's palette slots: colours, users, owners
//   Memory    scene memory, pools, node types; signal and tween pools
//   Audio     the music, the jingle, the effects playing
//   Time      PC microseconds per stage of the frame, over the last 4 seconds
//
// Clicking a sprite row or a VRAM run selects it; the game window outlines the
// sprites it concerns (platform.cpp).

#pragma once

#include "duality/platform/pc/monitor/counter_marks.h"
#include "duality/platform/pc/monitor/frame_history.h"
#include "duality/platform/pc/monitor/monitor_style.h"
#include "duality/platform/pc/monitor/resource_snapshot.h"

// What is selected in the monitor: a sprite node, or what owns a VRAM run (a
// texture, keyboard or label). Pointers only to compare with; never dereferenced.
struct MonitorSelection
{
    const void *node = nullptr;
    const void *owner = nullptr;
    bool empty() const { return !node && !owner; }
};

struct MonitorPanelInput
{
    const ResourceSnapshot &snapshot;
    const CounterMarks &marks;
    const FrameHistory &history;
    const monitor_style::Fonts &fonts;
    const char *sceneName;
    uint32_t frame;
};

namespace monitor_panels {

// The whole window's contents. Returns true if the marks should be reset.
bool draw(const MonitorPanelInput &in, MonitorSelection &selection);

} // namespace monitor_panels

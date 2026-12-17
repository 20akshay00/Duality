// The resource monitor's panels: one tab per resource, drawn with Dear ImGui from a
// ResourceSnapshot. PC only.
//
//   Overview         what needs attention (failed, full, past 3/4), then every counter
//                    with the two screens side by side; each section links to its tab
//   Sprites          each screen's OAM entries and the node each was built from
//   Graphics memory  each screen's three VRAM pools as maps of blocks, and its palette slots
//   3D               polygons, the command list, each node's meshes drawn, particles, sprites drawn
//                    as quads; 3D texture and palette memory as maps
//   Memory           scene memory, pools, node types; signal and tween pools
//   Sound            the music, the jingle, the effects playing
//   Console          the microphone (level, a Blow button), the battery (a level to try), the backlight
//   Time             PC microseconds per stage of the frame, over the last 4 seconds
//
// Names are plain words; hovering one shows what it is (CounterInfo::help). Clicking a
// sprite row or a VRAM run selects it; the game window outlines the sprites it concerns
// (platform.cpp).

#pragma once

#include "duality/pc_tools/monitor/counter_marks.h"
#include "duality/pc_tools/monitor/frame_history.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/pc_tools/monitor/resource_snapshot.h"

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

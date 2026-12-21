// MonitorWindow: the PC host's resource monitor (F4), a second window beside the
// game drawn with Dear ImGui. PC only. Design: docs/editor-plan.md, section 5.14.
//
// Every frame, open or not, it reads the counters (resource_snapshot.h) and keeps
// their highest values since the scene started (counter_marks.h) and the stage
// times (frame_history.h). While open it also reads the details and draws the
// panels (monitor_panels.h).
//
// platform.cpp owns one, and:
//   - passes it every SDL event first (handleEvent: true if it was the monitor's);
//   - calls frame() once per frame, after the game's screens are drawn;
//   - outlines in the game what selection() names.

#pragma once

#include "duality/nodes/servers/renderer.h"
#include "duality/pc_tools/monitor/counter_marks.h"
#include "duality/pc_tools/monitor/frame_history.h"
#include "duality/pc_tools/monitor/monitor_panels.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/pc_tools/monitor/resource_snapshot.h"

#include <SDL3/SDL.h>

#include <string>

class MonitorWindow
{
public:
    MonitorWindow() = default;
    ~MonitorWindow() { shutdown(); }
    MonitorWindow(const MonitorWindow &) = delete;
    MonitorWindow &operator=(const MonitorWindow &) = delete;

    // Open (beside `game`) or close. The window and ImGui are made on first open.
    void toggle(SDL_Window *game);
    bool isOpen() const { return open_; }
    // Close for good: ImGui and the window go. Before SDL_Quit (the host's quit()).
    void shutdown();

    // An SDL event: true if it belongs to the monitor's window (the game should
    // ignore it). F4 is the caller's to handle, from either window.
    bool handleEvent(const SDL_Event &event);

    // Once per frame. `displayMicros`: the display emulator's time this frame (frame_history.h).
    void frame(const DisplayEmulator &display, const DisplayState &state, uint32_t displayMicros);

    const MonitorSelection &selection() const { return selection_; }
    // Which sprite each OAM entry of the last frame came from (the renderer fills it in).
    const OamOwners &oamOwners() const { return owners_; }

private:
    void create(SDL_Window *game);

    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    bool open_ = false;
    monitor_style::Fonts fonts_;

    ResourceSnapshot snapshot_;
    CounterMarks marks_;
    FrameHistory history_;
    uint32_t monitorMicros_ = 0;    // the monitor's own work last frame
    const void *markedRoots_[2] = {}; // the roots the marks belong to (both trees'): a new one resets them
    std::string sceneNames_;          // the scenes shown, for the header
    MonitorSelection selection_;
    OamOwners owners_;            // the renderer writes it (recordOwners, at the first frame)
    QuadOwners quadOwners_;       // the same for sprites drawn as quads (recordQuads)
    const Node *callOwners_[DL_GEOMETRY_CALLS] = {}; // the node of each mesh call in the 3D list (recordCallOwners)
    bool recordingOwners_ = false;
};

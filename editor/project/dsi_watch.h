// DsiWatch: the editor's ear on a DSi over Wi-Fi (docs/remote-run.html, step R3). Project > Watch
// the DSi turns it on: it finds the paired DSi (dlrun, or a debug build sent with tools\dlsend)
// and writes what it says into Output, "DSi: ..." lines: debug::log lines, the link's own events.
// A panic is an error line and an entry in Problems (source "DSi"); a new program starting
// clears it. Frame figures aren't shown: seconds with dropped frames already arrive as log lines.
//
// The watching runs on a thread (link/dsi_watcher.h); the app polls every frame for what arrived.

#pragma once

#include "editor/app/output_log.h"
#include "editor/project/build_problems.h"
#include "link/dsi_watcher.h"

#include <mutex>
#include <optional>
#include <vector>

class DsiWatch
{
public:
    bool watching() const { return watcher_.running(); }
    void toggle(OutputLog &log);

    // Into `log`, what arrived since the last call. Returns the Problems entries for "DSi" when
    // they changed (a panic, or a new program clearing it).
    std::optional<std::vector<BuildProblem>> poll(OutputLog &log);

private:
    remote::DsiWatcher watcher_;
    std::mutex mutex_;
    std::vector<remote::WatchEvent> pending_; // written by the watcher's thread
};

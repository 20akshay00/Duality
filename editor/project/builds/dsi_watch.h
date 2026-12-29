// DsiWatch: the editor's ear on a DSi over Wi-Fi (docs/learning/remote-run.html, step R3). Project > Watch
// the DSi turns it on: it finds the paired DSi (dlreceive, or a debug build sent with tools\dlsend)
// and writes what it says into Output, "DSi: ..." lines: debug::log lines, the link's own events.
// A panic is an error line and an entry in Problems (source "DSi"); a new program starting
// clears it. The Frames reports go into a minute's history, for the DSi panel (step R5).
//
// The watching runs on a thread (dsi_link/send/dsi_watcher.h); the app polls every frame for what arrived.

#pragma once

#include "editor/output_log/output_log.h"
#include "editor/project/builds/build_problems.h"
#include "dsi_link/send/dsi_watcher.h"
#include "dsi_link/send/frames_history.h"

#include <mutex>
#include <optional>
#include <vector>

class DsiWatch
{
public:
    bool watching() const { return watcher_.running(); }
    void toggle(OutputLog &log);
    // Play sent a build to the DSi `mac`: watch it, unless something is watched already.
    void ensureWatching(const std::string &mac, OutputLog &log);
    // The program that announced itself since the last call (Program: "dlreceive" or a game), once.
    std::optional<std::string> takeProgramStarted();
    // dlreceive, not a game, is what the DSi runs (its frames aren't kept).
    bool receiverRunning() const;
    // The last minute of Frames reports (updated by poll).
    const dsi_link::FramesHistory &frames() const { return frames_; }

    // Into `log`, what arrived since the last call. Returns the Problems entries for "DSi" when
    // they changed (a panic, or a new program clearing it).
    std::optional<std::vector<BuildProblem>> poll(OutputLog &log);

private:
    void start(const std::string &mac); // "" for the first paired DSi found

    dsi_link::DsiWatcher watcher_;
    std::mutex mutex_;
    std::vector<dsi_link::WatchEvent> pending_; // written by the watcher's thread
    dsi_link::FramesHistory frames_;
    std::string program_;                       // the last Program announced
    std::optional<std::string> programStarted_; // not yet taken
};

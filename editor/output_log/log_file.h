// LogFile: the Output panel's lines, also in a file that outlives the editor (docs/crash-reports-plan.md, R1).
// Plain C++, tested (tests/editor/output_log/test_log_file.cpp).
//
// The folder is the duality folder's build/logs/: the full zip writes nothing outside its own folder.
// It keeps this session's log and the four before it; a crash often shows only when the editor is
// started again, so the session before the current one must survive that start:
//
//   editor.log    this session          editor.1.log  the one before ...  editor.4.log  the oldest
//
// Each line is flushed as it's written, so a crash right after a line still leaves it in the file.

#pragma once

#include "editor/output_log/output_log.h"

#include <filesystem>
#include <fstream>
#include <string>

class LogFile
{
public:
    static constexpr int OLD_LOGS = 4; // editor.1.log to editor.4.log

    // "editor.log" for age 0, "editor.N.log" for the session N starts ago.
    static std::string fileName(int age);

    // Moves the old logs along (the oldest goes), starts a new editor.log in `folder` (made if
    // missing) and writes `firstLine` to it. Returns what went wrong, or "": a log that couldn't
    // be moved along still leaves the file open, appended to.
    std::string open(const std::filesystem::path &folder, const std::string &firstLine);
    bool isOpen() const { return out_.is_open(); }
    const std::filesystem::path &path() const { return path_; }

    // "14:03:27 warning  text" (the time is skipped when secondsOfDay is -1).
    void write(LogLevel level, int secondsOfDay, const std::string &text);

private:
    std::ofstream out_;
    std::filesystem::path path_;
};

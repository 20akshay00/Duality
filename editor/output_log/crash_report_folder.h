// CrashReportFolder: the editor's crash reports in the duality folder's build/crash-reports/, and
// which one the user was last told about (docs/crash-reports-plan.md, R2). Plain C++, tested
// (tests/editor/output_log/test_crash_report_folder.cpp).
//
// The crash handler (duality/platform/pc/crash_report/crash_handler.h) writes a report named for the
// session's start time, so names sort by time. The next start offers the newest report once:
// last-shown.txt holds its name afterwards.

#pragma once

#include <ctime>
#include <filesystem>
#include <string>

class CrashReportFolder
{
public:
    static constexpr const char *LAST_SHOWN_FILE = "last-shown.txt";

    // "editor-2026-12-21-140327.txt" for a session started at that local time.
    static std::string reportName(const std::tm &started);

    // Makes `folder` if missing. Returns what went wrong, or "".
    std::string open(const std::filesystem::path &folder);
    const std::filesystem::path &folder() const { return folder_; }

    // The newest report's file name if the user hasn't been told about it, else "".
    std::string newestUnshown() const;
    void markShown(const std::string &name) const;

private:
    std::filesystem::path folder_;
};

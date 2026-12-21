// The editor's crash reports folder: report names, and the newest report offered only once
// (editor/output_log/crash_report_folder.h).

#include "editor/output_log/crash_report_folder.h"
#include "tests/check.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

fs::path freshReportsFolder(const char *name)
{
    const fs::path root = fs::temp_directory_path() / name;
    fs::remove_all(root);
    return root / "crash-reports";
}

void touch(const fs::path &path) { std::ofstream(path) << "duality crash report\n"; }

} // namespace

TEST(crash_report_names_sort_by_time)
{
    std::tm started{};
    started.tm_year = 2026 - 1900;
    started.tm_mon = 11;
    started.tm_mday = 21;
    started.tm_hour = 9;
    started.tm_min = 3;
    started.tm_sec = 7;
    CHECK(CrashReportFolder::reportName(started) == "editor-2026-12-21-090307.txt");
}

TEST(crash_report_offered_once)
{
    CrashReportFolder reports;
    CHECK(reports.open(freshReportsFolder("duality_crash_reports_once")) == "");
    CHECK(fs::is_directory(reports.folder()));
    CHECK(reports.newestUnshown() == ""); // no reports yet

    touch(reports.folder() / "editor-2026-12-20-100000.txt");
    touch(reports.folder() / "editor-2026-12-21-090000.txt");
    touch(reports.folder() / "notes.txt"); // not a report
    CHECK(reports.newestUnshown() == "editor-2026-12-21-090000.txt");

    reports.markShown("editor-2026-12-21-090000.txt");
    CHECK(reports.newestUnshown() == ""); // told once

    touch(reports.folder() / "editor-2026-12-21-120000.txt"); // a later crash is offered again
    CHECK(reports.newestUnshown() == "editor-2026-12-21-120000.txt");
}

#include "editor/output_log/crash_report_folder.h"

#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

std::string CrashReportFolder::reportName(const std::tm &started)
{
    char name[48];
    std::strftime(name, sizeof name, "editor-%Y-%m-%d-%H%M%S.txt", &started);
    return name;
}

std::string CrashReportFolder::open(const fs::path &folder)
{
    folder_ = folder;
    std::error_code error;
    fs::create_directories(folder, error);
    return error ? "can't make " + folder.string() + ": " + error.message() : "";
}

std::string CrashReportFolder::newestUnshown() const
{
    std::string newest;
    std::error_code error;
    for (fs::directory_iterator it(folder_, error), end; !error && it != end; it.increment(error))
    {
        const std::string name = it->path().filename().string();
        if (name.rfind("editor-", 0) == 0 && it->path().extension() == ".txt" && name > newest)
            newest = name;
    }
    std::string shown;
    std::ifstream in(folder_ / LAST_SHOWN_FILE);
    std::getline(in, shown);
    return newest > shown ? newest : "";
}

void CrashReportFolder::markShown(const std::string &name) const
{
    std::ofstream(folder_ / LAST_SHOWN_FILE, std::ios::binary) << name << '\n';
}

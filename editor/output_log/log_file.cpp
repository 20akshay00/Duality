#include "editor/output_log/log_file.h"

#include <cstdio>
#include <system_error>

std::string LogFile::fileName(int age)
{
    return age == 0 ? "editor.log" : "editor." + std::to_string(age) + ".log";
}

std::string LogFile::open(const std::filesystem::path &folder, const std::string &firstLine)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec)
        return "can't make the folder " + folder.generic_string() + ": " + ec.message();

    // Oldest first, so each name is free before the next one moves onto it (Windows' rename
    // won't replace a file another program holds open).
    std::string problem;
    fs::remove(folder / fileName(OLD_LOGS), ec);
    if (ec)
        problem = "can't remove " + fileName(OLD_LOGS) + ": " + ec.message();
    for (int age = OLD_LOGS - 1; age >= 0 && problem.empty(); age--)
    {
        const fs::path from = folder / fileName(age);
        if (!fs::exists(from, ec))
            continue;
        fs::rename(from, folder / fileName(age + 1), ec);
        if (ec)
            // Most likely another editor is running and holds editor.log: share it.
            problem = "can't move " + fileName(age) + " to " + fileName(age + 1) + ": " + ec.message();
    }

    path_ = folder / fileName(0);
    out_.open(path_, std::ios::app | std::ios::binary); // binary: LF lines on every system
    if (!out_)
        return "can't write " + path_.generic_string();
    out_ << firstLine << '\n';
    out_.flush();
    return problem;
}

void LogFile::write(LogLevel level, int secondsOfDay, const std::string &text)
{
    if (!out_.is_open())
        return;
    if (secondsOfDay >= 0)
    {
        char time[16];
        std::snprintf(time, sizeof time, "%02d:%02d:%02d ", secondsOfDay / 3600, secondsOfDay / 60 % 60,
                      secondsOfDay % 60);
        out_ << time;
    }
    out_ << (level == LogLevel::Error ? "error    " : level == LogLevel::Warning ? "warning  " : "info     ") << text
         << '\n';
    out_.flush();
}

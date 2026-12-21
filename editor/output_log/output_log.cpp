#include "editor/output_log/output_log.h"

#include "editor/output_log/log_file.h"

#include <cstdio>
#include <ctime>

OutputLog::OutputLog() : file_(std::make_unique<LogFile>()) {}
OutputLog::~OutputLog() = default;

void OutputLog::openFile(const std::filesystem::path &folder, const std::string &firstLine)
{
    if (const std::string problem = file_->open(folder, firstLine); !problem.empty())
        warning("The editor's log file: " + problem);
}

std::filesystem::path OutputLog::filePath() const
{
    return file_->path();
}

void OutputLog::add(LogLevel level, const std::string &text)
{
    if (lines_.size() >= MAX_LINES)
        lines_.erase(lines_.begin(), lines_.begin() + MAX_LINES / 4);
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    const int secondsOfDay = local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    lines_.push_back({level, text, secondsOfDay});
    file_->write(level, secondsOfDay, text);
    // Also on the terminal the editor was started from, for when the window is gone.
    std::fprintf(level == LogLevel::Info ? stdout : stderr, "%s%s\n",
                 level == LogLevel::Error ? "error: " : level == LogLevel::Warning ? "warning: " : "", text.c_str());
}

int OutputLog::errorsSince(size_t line) const
{
    int n = 0;
    for (size_t i = line; i < lines_.size(); i++)
        n += lines_[i].level == LogLevel::Error;
    return n;
}

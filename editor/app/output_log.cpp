#include "editor/app/output_log.h"

#include <cstdio>

void OutputLog::add(LogLevel level, const std::string &text)
{
    if (lines_.size() >= MAX_LINES)
        lines_.erase(lines_.begin(), lines_.begin() + MAX_LINES / 4);
    lines_.push_back({level, text});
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

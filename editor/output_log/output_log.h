// OutputLog: the editor's messages (opened, saved, problems), shown in the Output
// panel. Later also the build's and the running game's output (section 5.14).

#pragma once

#include <string>
#include <vector>

enum class LogLevel : unsigned char
{
    Info,
    Warning,
    Error,
};

struct LogLine
{
    LogLevel level;
    std::string text;
    int secondsOfDay = -1; // when it arrived, local time (OutputLog::add); -1: not stamped
};

class OutputLog
{
public:
    static constexpr size_t MAX_LINES = 2000; // older lines go

    void info(const std::string &text) { add(LogLevel::Info, text); }
    void warning(const std::string &text) { add(LogLevel::Warning, text); }
    void error(const std::string &text) { add(LogLevel::Error, text); }
    void add(LogLevel level, const std::string &text);
    void clear() { lines_.clear(); }

    const std::vector<LogLine> &lines() const { return lines_; }
    int errorsSince(size_t line) const; // errors from line `line` on (for a badge on the tab)

private:
    std::vector<LogLine> lines_;
};

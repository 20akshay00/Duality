// OutputLog: the editor's messages (opened, saved, problems), shown in the Output
// panel. Later also the build's and the running game's output (section 5.14).
// Every line also goes to the terminal and, once openFile has run, to build/logs/editor.log (LogFile).

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class LogFile;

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

    OutputLog();
    ~OutputLog();

    // Starts the log file in `folder` (LogFile::open), before anything else is logged; a problem is
    // logged as a warning and the editor goes on without the file, or with it unrotated.
    void openFile(const std::filesystem::path &folder, const std::string &firstLine);
    std::filesystem::path filePath() const; // empty until openFile

    void info(const std::string &text) { add(LogLevel::Info, text); }
    void warning(const std::string &text) { add(LogLevel::Warning, text); }
    void error(const std::string &text) { add(LogLevel::Error, text); }
    void add(LogLevel level, const std::string &text);
    void clear() { lines_.clear(); }

    const std::vector<LogLine> &lines() const { return lines_; }
    int errorsSince(size_t line) const; // errors from line `line` on (for a badge on the tab)

private:
    std::vector<LogLine> lines_;
    std::unique_ptr<LogFile> file_;
};

// CodeEditor: opens game source files in the user's code editor (docs/editor-plan.md,
// section 5.10, option A: an external editor, well integrated).
//
// The command is a line with {file} and {line} in it, VS Code's by default:
//
//     code -r -g {file}:{line}      -r: in the window already open; -g: at the line
//
// It can be changed (Edit > Code editor command), e.g. `subl {file}:{line}` or
// `notepad++ -n{line} {file}`. On Windows it runs through cmd.exe, since `code` is a
// batch file (code.cmd), with {file} quoted; elsewhere it's split at spaces and run
// directly. Files open one after another on a thread of their own (the editor never
// waits); a command that fails (not found, an error) is reported by poll().

#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class CodeEditor
{
public:
    static constexpr const char *DEFAULT_COMMAND = "code -r -g {file}:{line}";

    struct Location
    {
        std::string file; // a full path
        int line = 1;
    };

    ~CodeEditor(); // waits for a command that's running

    // Opens the files in order (the last ends up in front) with `command`.
    void open(const std::string &command, std::vector<Location> files);
    // Called every frame: what went wrong since the last call, one message each.
    std::vector<std::string> poll();

    // The command with {file} and {line} filled in, as it is run (for messages, and on
    // Windows the line cmd.exe gets).
    static std::string commandLine(const std::string &command, const Location &at);

private:
    void join();

    std::thread worker_;
    std::atomic<bool> finished_{true};
    std::mutex errorsMutex_;
    std::vector<std::string> errors_;
};

// runProcess: run a program to its end and collect what it writes (stdout and stderr
// together). For the editor's helpers: the game's registry build, the code editor.
// It blocks, so callers run it on a thread of their own.

#pragma once

#include <string>
#include <vector>

struct ProcessResult
{
    bool started = false; // false: it couldn't be run (`output` says why)
    int exitCode = -1;
    std::string output;
};

// `args`: the program and its arguments. `windowsCommandLine`: if not empty, the exact
// line Windows' CreateProcess gets instead of one made from `args` (cmd.exe's quoting
// isn't the usual one); ignored elsewhere. `folder`: the working directory ("" for ours).
ProcessResult runProcess(const std::vector<std::string> &args, const std::string &windowsCommandLine,
                         const std::string &folder);

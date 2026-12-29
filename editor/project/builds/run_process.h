// runProcess: run a program to its end and collect what it writes (stdout and stderr
// together). For the editor's helpers: the game's registry build, the code editor.
// It blocks, so callers run it on a thread of their own.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Environment;

// A change to the environment a child process gets: `value` replaces the variable, or none
// removes it. The editor's own environment is left as it is.
struct EnvironmentChange
{
    std::string name;
    std::optional<std::string> value;
};
using EnvironmentChanges = std::vector<EnvironmentChange>;

// The editor's environment with `changes` made, for SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER;
// nullptr when there are none (the child inherits ours). The caller frees it with SDL_DestroyEnvironment.
SDL_Environment *createChildEnvironment(const EnvironmentChanges &changes);

struct ProcessResult
{
    bool started = false; // false: it couldn't be run (`output` says why)
    int exitCode = -1;
    std::string output;
};

// `args`: the program and its arguments. `windowsCommandLine`: if not empty, the exact
// line Windows' CreateProcess gets instead of one made from `args` (cmd.exe's quoting
// isn't the usual one); ignored elsewhere. `folder`: the working directory ("" for ours).
// `onOutput`: called with each piece of output as it comes, on this thread.
ProcessResult runProcess(const std::vector<std::string> &args, const std::string &windowsCommandLine,
                         const std::string &folder, const EnvironmentChanges &environment = {},
                         const std::function<void(std::string_view)> &onOutput = {});

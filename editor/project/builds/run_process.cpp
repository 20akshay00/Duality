#include "editor/project/builds/run_process.h"

#include <SDL3/SDL.h>

ProcessResult runProcess(const std::vector<std::string> &args, const std::string &windowsCommandLine,
                         const std::string &folder)
{
    ProcessResult result;
    std::vector<const char *> argv;
    for (const std::string &a : args)
        argv.push_back(a.c_str());
    argv.push_back(nullptr);

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)argv.data());
    if (!windowsCommandLine.empty())
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_CMDLINE_STRING, windowsCommandLine.c_str());
    if (!folder.empty())
        SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, false);
    if (SDL_Process *process = SDL_CreateProcessWithProperties(props))
    {
        result.started = true;
        // Read what it writes until the process itself has ended. (Not until the pipe
        // closes, as SDL_ReadProcess does: a process it started can keep its end of the
        // pipe open after it is over, as the MSYS shell's helpers do.)
        SDL_IOStream *out = SDL_GetProcessOutput(process);
        char buffer[4096];
        bool ended = false;
        while (true)
        {
            const size_t n = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0;
            result.output.append(buffer, n);
            if (n > 0)
                continue;
            if (ended)
                break; // ended, and nothing more to read
            ended = SDL_WaitProcess(process, false, &result.exitCode);
            if (!ended)
                SDL_Delay(20);
        }
        SDL_DestroyProcess(process);
    }
    else
        result.output = SDL_GetError();
    SDL_DestroyProperties(props);
    return result;
}

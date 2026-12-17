// The PC host's crash screen: the message goes to the console and a message
// box, then the program aborts. In a replay (host_options.h) nobody is there to close
// the box: the message goes to the console alone and the program exits with code 2.
//
// Under a debugger (VS Code's F5, .vscode/launch.json) the debugger stops first:
// at core::panic (a breakpoint the launch configuration sets), or at the faulty
// instruction for crashes and failed UBSan checks. Without one, the crash handler
// below at least says what happened instead of the window just vanishing.

#include "duality/core/assert.h"
#include "duality/platform/pc/host_options.h"

#include <SDL3/SDL.h>

#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    char message[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof message, fmt, args);
    va_end(args);

    char full[1400];
    std::snprintf(full, sizeof full, "%s\n\nat %s:%d", message, file, line);
    std::fprintf(stderr, "PANIC: %s\n  at %s:%d\n", message, file, line);
    std::fflush(stderr);
    if (hostOptions().replaying())
        std::_Exit(2); // no destructors: the program is in an unknown state
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality: panic", full, nullptr);
    std::abort();
}

} // namespace core

namespace {

// Runs when the program crashes outside a debugger. The PC build has UBSan in trap
// mode (duality.mk): a failed check executes an illegal instruction, so SIGILL here
// almost always means undefined behaviour. A signal handler should do very little;
// we're about to exit anyway, so printing and a message box are acceptable.
void onCrash(int sig)
{
    const char *what = sig == SIGILL  ? "undefined behaviour (a UBSan check failed)"
                       : sig == SIGSEGV ? "invalid memory access (segmentation fault)"
                       : sig == SIGFPE  ? "arithmetic error (division by zero?)"
                                        : "crash";
    char message[512];
    std::snprintf(message, sizeof message,
                  "%s\n\nRun under the debugger to see the line: VS Code's F5 "
                  "(build pc DEBUG=1, then gdb).",
                  what);
    std::fprintf(stderr, "CRASH: %s\n", message);
    std::fflush(stderr);
    if (hostOptions().replaying())
        std::_Exit(2);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality: crash", message, nullptr);
    std::_Exit(3);
}

// Installed before main() by a static object's constructor (like the registry's Registrars).
const struct CrashHandlers
{
    CrashHandlers()
    {
        const int signals[] = {SIGILL, SIGSEGV, SIGFPE};
        for (int sig : signals)
            std::signal(sig, onCrash);
    }
} crashHandlers;

} // namespace

// The PC host's crash screen: the message goes to the console and a message
// box, then the program exits with code 3. In a replay (host_options.h) nobody is there to close
// the box: the message goes to the console alone and the program exits with code 2.
//
// Under a debugger (VS Code's F5, .vscode/launch.json) the debugger stops first:
// at core::panic (a breakpoint the launch configuration sets), or at the faulty
// instruction for crashes and failed UBSan checks. Without one, the crash handler
// (installed below) prints a report with the addresses and says what happened, instead of the
// window just vanishing.

#include "duality/core/assert.h"
#include "duality/platform/pc/crash_report/crash_handler.h"
#include "duality/platform/pc/host_options.h"

#include <SDL3/SDL.h>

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
    std::_Exit(3); // not abort(): the crash handler catches SIGABRT, and a panic is no crash
}

} // namespace core

namespace {

// Runs after the crash handler (crash_report/crash_handler.h) has written its report, addresses
// included, to the terminal. The PC build has UBSan in trap mode (duality.mk): a failed check
// executes an illegal instruction, so SIGILL almost always means undefined behaviour. We're about
// to exit anyway, so the message box is acceptable here, though not in the handler's own code.
void afterCrashReport(const char *what)
{
    if (hostOptions().replaying())
        std::_Exit(2);
    char message[512];
    std::snprintf(message, sizeof message,
                  "%s\n\nThe crash report with its addresses is in the terminal. Run under the debugger "
                  "to see the line: VS Code's F5 (build pc DEBUG=1, then gdb).",
                  what);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality: crash", message, nullptr);
    std::_Exit(3);
}

// Installed before main() by a static object's constructor (like the registry's Registrars).
const struct CrashHandlers
{
    CrashHandlers()
    {
        crash_handler::Setup setup;
        setup.program = "duality PC host";
        setup.afterReport = afterCrashReport;
        crash_handler::install(setup);
    }
} crashHandlers;

} // namespace

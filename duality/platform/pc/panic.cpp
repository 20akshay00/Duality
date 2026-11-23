// The PC host's crash screen: the message goes to the console and a message
// box, then the program aborts (which stops in the debugger, if one is attached).

#include "duality/core/assert.h"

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
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "duality: panic", full, nullptr);
    std::abort();
}

} // namespace core

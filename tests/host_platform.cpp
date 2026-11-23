// The platform layer for the PC test build: just enough for the engine to
// link and for asserts to be testable.
//
// core::panic throws test::Panic instead of halting, so CHECK_PANICS can
// observe it. Exceptions are disabled in the DS build, but this file is only
// ever compiled for the PC tests.

#include "duality/core/assert.h"
#include "duality/platform/platform.h"
#include "tests/check.h"

#include <cstdarg>
#include <cstdio>

namespace core {

void panic(const char *file, int line, const char *fmt, ...)
{
    char message[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
    throw test::Panic{std::string(message) + " (" + file + ":" + std::to_string(line) + ")"};
}

} // namespace core

namespace platform {

void pollInput(input::RawInput &raw) { raw = {}; }
int frameTimePercent() { return 0; }
void waitForVBlank() {}

} // namespace platform

#include "duality/core/debug.h"

#include <cstdarg>
#include <cstdio>

namespace debug {

void log(const char *fmt, ...)
{
    // One write per line: the DS's debug port shows each write as it arrives.
    char line[256];
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(line, sizeof line - 1, fmt, args);
    va_end(args);
    if (n < 0)
        return;
    if (n > int(sizeof line) - 2)
        n = int(sizeof line) - 2;
    line[n] = '\n';
    std::fwrite(line, 1, size_t(n) + 1, stderr);
}

} // namespace debug

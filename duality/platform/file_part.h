// Part of a file through stdio, for the platforms' card and ROM files (card::read, rom::read).

#pragma once

#include <cstdint>
#include <cstdio>

namespace platform {

// Reads at most `capacity` bytes of `f` from byte `offset` on, and closes it. How many it read (0 past the
// end), or -1 if `f` is null or the read failed.
inline int readPartAndClose(std::FILE *f, uint32_t offset, uint8_t *out, int capacity)
{
    if (!f)
        return -1;
    size_t n = 0;
    bool failed = std::fseek(f, long(offset), SEEK_SET) != 0;
    if (!failed && capacity > 0)
    {
        n = std::fread(out, 1, size_t(capacity), f);
        failed = std::ferror(f);
    }
    std::fclose(f);
    return failed ? -1 : int(n);
}

} // namespace platform

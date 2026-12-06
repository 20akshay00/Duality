// Files in the ROM on the PC host (platform.h; docs/learning/streaming.html): the folder the build
// packs into the DS's ROM, build/nitrofs/, read from the game's folder (the host's current
// one), so both platforms read the same bytes.

#include "duality/platform/platform.h"

#include <cstdio>

namespace {

std::FILE *files[platform::ROM_FILES] = {};

std::FILE *fileAt(int file) { return file >= 0 && file < platform::ROM_FILES ? files[file] : nullptr; }

} // namespace

namespace platform {

int openRomFile(const char *path)
{
    for (int i = 0; i < ROM_FILES; i++)
        if (!files[i])
        {
            char full[256];
            std::snprintf(full, sizeof full, "build/nitrofs/%s", path);
            files[i] = std::fopen(full, "rb");
            return files[i] ? i : -1;
        }
    return -1;
}

int readRomFile(int file, void *to, int bytes)
{
    std::FILE *f = fileAt(file);
    return f && bytes > 0 ? int(std::fread(to, 1, size_t(bytes), f)) : 0;
}

bool seekRomFile(int file, uint32_t offset)
{
    std::FILE *f = fileAt(file);
    return f && std::fseek(f, long(offset), SEEK_SET) == 0;
}

void closeRomFile(int file)
{
    if (std::FILE *f = fileAt(file))
    {
        std::fclose(f);
        files[file] = nullptr;
    }
}

} // namespace platform

// Files in the ROM on the DS (platform.h; docs/learning/streaming.html): NitroFS, BlocksDS's reader of
// the file system ndstool packs after the program. Mounted on first use: nitroFSInit finds
// the ROM itself (a cartridge's card reads, or the .nds file on an SD card through the
// path the loader passed in argv[0]). Paths become "nitro:/PATH"; reads go through stdio.

#include "duality/platform/platform.h"

#include <filesystem.h>
#include <nds.h>

#include <cstdio>

namespace {

enum class Mount : uint8_t
{
    NotTried,
    Mounted,
    Failed,
};
Mount mount = Mount::NotTried;
std::FILE *files[platform::ROM_FILES] = {};

bool mounted()
{
    if (mount == Mount::NotTried)
        mount = nitroFSInit(nullptr) ? Mount::Mounted : Mount::Failed;
    return mount == Mount::Mounted;
}

std::FILE *fileAt(int file) { return file >= 0 && file < platform::ROM_FILES ? files[file] : nullptr; }

} // namespace

namespace platform {

int openRomFile(const char *path)
{
    if (!mounted())
        return -1;
    for (int i = 0; i < ROM_FILES; i++)
        if (!files[i])
        {
            char full[256];
            std::snprintf(full, sizeof full, "nitro:/%s", path);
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

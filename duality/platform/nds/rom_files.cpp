// Files in the ROM on the DS (platform.h; docs/learning/streaming.html): NitroFS, BlocksDS's reader of
// the file system ndstool packs after the program. Mounted on first use: nitroFSInit finds
// the ROM itself (a cartridge's card reads, or the .nds file on an SD card through the
// path the loader passed in argv[0]). Paths become "nitro:/PATH"; reads go through stdio.

#include "duality/platform/file_part.h"
#include "duality/platform/platform.h"

#include <dirent.h>
#include <filesystem.h>
#include <nds.h>

#include <cstdio>
#include <cstring>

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

// The game's own files (platform/rom.h).
namespace {
bool gamePath(const char *path, char (&out)[256])
{
    // No '/' at the end: "" is the folder itself.
    const int n = std::snprintf(out, sizeof out, path[0] ? "nitro:/files/%s" : "nitro:/files", path);
    return n > 0 && n < int(sizeof out) && mounted();
}
} // namespace

int gameFileSize(const char *path)
{
    char full[256];
    std::FILE *f = gamePath(path, full) ? std::fopen(full, "rb") : nullptr;
    if (!f)
        return -1;
    const long size = std::fseek(f, 0, SEEK_END) == 0 ? std::ftell(f) : -1;
    std::fclose(f);
    return int(size);
}

int readGameFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    char full[256];
    std::FILE *f = gamePath(path, full) ? std::fopen(full, "rb") : nullptr;
    if (!f)
        return -1;
    // Past the end is 0 bytes on every platform, whatever the file system's seek makes of it.
    if (std::fseek(f, 0, SEEK_END) == 0 && offset >= uint32_t(std::ftell(f)))
    {
        std::fclose(f);
        return 0;
    }
    return readPartAndClose(f, offset, out, capacity);
}

bool listGameFolder(const char *path, FolderEntryFunction each, void *context)
{
    char full[256];
    DIR *dir = gamePath(path, full) ? opendir(full) : nullptr;
    if (!dir)
        return false;
    while (dirent *e = readdir(dir))
        if (std::strcmp(e->d_name, ".") != 0 && std::strcmp(e->d_name, "..") != 0)
            each(e->d_name, e->d_type == DT_DIR, context);
    closedir(dir);
    return true;
}

} // namespace platform

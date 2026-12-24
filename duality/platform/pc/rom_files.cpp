// Files in the ROM on the PC host (platform.h; docs/learning/streaming.html): the folder the build
// packs into the DS's ROM, build/nitrofs/, read from the game's folder (the host's current
// one), so both platforms read the same bytes.

#include "duality/platform/file_part.h"
#include "duality/platform/pc/exact_case_path.h"
#include "duality/platform/platform.h"

#include <cstdio>
#include <filesystem>
#include <optional>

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

// The game's own files (platform/rom.h).
namespace {
std::optional<std::filesystem::path> gamePath(const char *path) { return exactCasePath("build/nitrofs/files", path); }
} // namespace

int gameFileSize(const char *path)
{
    const auto full = gamePath(path);
    std::error_code ec;
    if (!full || !std::filesystem::is_regular_file(*full, ec))
        return -1;
    const auto size = std::filesystem::file_size(*full, ec);
    return ec ? -1 : int(size);
}

int readGameFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    if (gameFileSize(path) < 0) // missing, or a folder, which Linux would open
        return -1;
    const auto full = gamePath(path);
#ifdef _WIN32
    std::FILE *f = _wfopen(full->c_str(), L"rb"); // the wide path: names beyond the ANSI code page
#else
    std::FILE *f = std::fopen(full->c_str(), "rb");
#endif
    return readPartAndClose(f, offset, out, capacity);
}

bool listGameFolder(const char *path, FolderEntryFunction each, void *context)
{
    const auto full = gamePath(path);
    std::error_code ec;
    if (!full || !std::filesystem::is_directory(*full, ec))
        return false;
    for (const auto &e : std::filesystem::directory_iterator(*full, ec))
    {
        const std::u8string name = e.path().filename().u8string();
        each(reinterpret_cast<const char *>(name.c_str()), e.is_directory(ec), context);
    }
    return true;
}

} // namespace platform

// Save storage for the PC host (platform.h; docs/learning/save-data.html): files in
// SDL's preference folder for the game (Windows: %APPDATA%\duality\NAME\), or in
// DUALITY_SAVE_DIR if it is set. The card (readCardFile, listCardFolder): DUALITY_CARD_DIR.

#include "duality/platform/pc/host_options.h"
#include "duality/platform/platform.h"

#include <SDL3/SDL.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace platform {

namespace {
std::string dir_;
int state_ = 0; // 0: not mounted yet; 1: available; -1: unavailable

std::string pathOf(const char *name) { return dir_ + name; }
} // namespace

bool storageAvailable()
{
    if (state_ == 0)
    {
        // A second player's game beside the first (--player 2) is another console: another card.
        const int player = hostOptions().player;
        const std::string folder = std::string(gameName) + (player > 1 ? "-player" + std::to_string(player) : "");
        if (const char *env = std::getenv("DUALITY_SAVE_DIR"); env && env[0])
        {
            dir_ = env;
            if (dir_.back() != '/' && dir_.back() != '\\')
                dir_ += '/';
        }
        else if (char *pref = SDL_GetPrefPath("duality", folder.c_str())) // created if missing
        {
            dir_ = pref;
            SDL_free(pref);
        }
        std::error_code ec;
        if (!dir_.empty())
            std::filesystem::create_directories(std::filesystem::path(dir_), ec);
        state_ = !dir_.empty() && !ec ? 1 : -1;
        std::fprintf(stderr, state_ == 1 ? "duality: saves in %s\n" : "duality: no save folder (%s)\n",
                     state_ == 1 ? dir_.c_str() : SDL_GetError());
    }
    return state_ == 1;
}

int readFile(const char *name, uint8_t *out, int capacity)
{
    if (!storageAvailable())
        return -1;
    std::FILE *f = std::fopen(pathOf(name).c_str(), "rb");
    if (!f)
        return -1;
    const size_t n = capacity > 0 ? std::fread(out, 1, size_t(capacity), f) : 0;
    const bool failed = std::ferror(f);
    std::fclose(f);
    return failed ? -1 : int(n);
}

bool writeFile(const char *name, const uint8_t *data, int size)
{
    if (!storageAvailable())
        return false;
    std::FILE *f = std::fopen(pathOf(name).c_str(), "wb");
    if (!f)
        return false;
    bool ok = std::fwrite(data, 1, size_t(size), f) == size_t(size);
    ok &= std::fflush(f) == 0;
    ok &= std::fclose(f) == 0;
    return ok;
}

bool renameFile(const char *from, const char *to)
{
    return storageAvailable() && std::rename(pathOf(from).c_str(), pathOf(to).c_str()) == 0;
}

bool removeFile(const char *name)
{
    if (!storageAvailable())
        return false;
    errno = 0;
    return std::remove(pathOf(name).c_str()) == 0 || errno == ENOENT;
}

// Files anywhere on the card: a folder standing in for it, DUALITY_CARD_DIR (the host's --card).
// Paths are UTF-8, as FatFs gives them on the DS.
namespace {
bool cardPath(const char *path, std::filesystem::path &out)
{
    static int said = 0; // say once where the card is, or that there's none
    const char *root = std::getenv("DUALITY_CARD_DIR");
    if (!root || !root[0])
    {
        if (!said++)
            std::fprintf(stderr, "duality: no card (run with --card FOLDER to read files on one)\n");
        return false;
    }
    if (!said++)
        std::fprintf(stderr, "duality: card in %s\n", root);
    const auto utf8 = [](const char *s) { return std::filesystem::path(reinterpret_cast<const char8_t *>(s)); };
    out = utf8(root) / utf8(path);
    return true;
}
} // namespace

int readCardFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    std::filesystem::path full;
    if (!cardPath(path, full))
        return -1;
#ifdef _WIN32
    std::FILE *f = _wfopen(full.c_str(), L"rb"); // the wide path: names beyond the ANSI code page
#else
    std::FILE *f = std::fopen(full.c_str(), "rb");
#endif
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

const char *cardRoot()
{
    std::filesystem::path unused;
    return cardPath("", unused) ? "sd:/" : "";
}

bool writeCardFile(const char *path, const uint8_t *data, int size)
{
    std::filesystem::path full;
    if (!cardPath(path, full))
        return false;
    std::filesystem::path fresh = full;
    fresh += ".new";
#ifdef _WIN32
    std::FILE *f = _wfopen(fresh.c_str(), L"wb");
#else
    std::FILE *f = std::fopen(fresh.c_str(), "wb");
#endif
    if (!f)
        return false;
    bool ok = std::fwrite(data, 1, size_t(size), f) == size_t(size);
    ok &= std::fflush(f) == 0;
    ok &= std::fclose(f) == 0;
    std::error_code ec;
    if (!ok)
    {
        std::filesystem::remove(fresh, ec);
        return false;
    }
    // As on the DS: remove, then rename (FAT's rename won't replace a file).
    std::filesystem::remove(full, ec);
    if (ec)
        return false;
    std::filesystem::rename(fresh, full, ec);
    return !ec;
}

bool listCardFolder(const char *path, CardEntryFunction each, void *context)
{
    std::filesystem::path full;
    std::error_code ec;
    if (!cardPath(path, full) || !std::filesystem::is_directory(full, ec))
        return false;
    for (const auto &e : std::filesystem::directory_iterator(full, ec))
    {
        const std::u8string name = e.path().filename().u8string();
        each(reinterpret_cast<const char *>(name.c_str()), e.is_directory(ec), context);
    }
    return true;
}

} // namespace platform

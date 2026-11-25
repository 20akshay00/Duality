// Save storage for the PC host (platform.h; docs/save-data.html): files in
// SDL's preference folder for the game (Windows: %APPDATA%\duality\NAME\), or in
// DUALITY_SAVE_DIR if it is set.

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
        if (const char *env = std::getenv("DUALITY_SAVE_DIR"); env && env[0])
        {
            dir_ = env;
            if (dir_.back() != '/' && dir_.back() != '\\')
                dir_ += '/';
        }
        else if (char *pref = SDL_GetPrefPath("duality", DL_GAME_NAME)) // created if missing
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

} // namespace platform

// Save storage on the DSi and DS (platform.h; docs/save-data.html, section 2).
//
// BlocksDS's FAT file system (FatFs) behind the C library: fatInitDefault()
// mounts the DSi's own SD slot ("sd:/") in DSi mode, or a flashcart's card
// through its DLDI driver ("fat:/") on a DS; fatGetDefaultDrive() says which.
// Saves go to <drive>/data/NAME/ (NAME: the Makefile's, platform::gameName).
// Mounting happens on the first call (a game's first save::load), once; it costs
// about 20 KB of RAM for the cache. Without a card it fails, and so does every
// file call afterwards: the game runs without saving.

#include "duality/platform/platform.h"

#include <fat.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h> // _exit

namespace platform {

namespace {
char dir_[64];  // "sd:/data/catcher/"
int state_ = 0; // 0: not mounted yet; 1: available; -1: unavailable

// A folder that may already exist.
bool makeDir(const char *path) { return mkdir(path, 0777) == 0 || errno == EEXIST; }

struct FilePath
{
    char text[128];
};

FilePath pathOf(const char *name)
{
    FilePath p;
    std::snprintf(p.text, sizeof p.text, "%s%s", dir_, name);
    return p;
}
} // namespace

bool storageAvailable()
{
    if (state_ == 0)
    {
        state_ = -1;
        if (fatInitDefault())
        {
            const char *drive = fatGetDefaultDrive(); // "sd:/" (DSi) or "fat:/" (DS)
            char data[24];
            std::snprintf(data, sizeof data, "%sdata", drive);
            int n = std::snprintf(dir_, sizeof dir_, "%sdata/%s/", drive, gameName);
            if (n > 0 && n < int(sizeof dir_) && makeDir(data))
            {
                dir_[n - 1] = '\0'; // mkdir without the final '/'
                const bool ok = makeDir(dir_);
                dir_[n - 1] = '/';
                if (ok)
                {
                    state_ = 1;
                    // The DSi's power button: the ARM7 asks the ARM9 to reset, and libnds
                    // 1.25 calls exit(0) from inside the FIFO interrupt. exit() then runs
                    // the C++ destructors and the C library's and file system's clean-up,
                    // still in the interrupt, where libnds forbids thread-local data
                    // (errno; the DSi's SD driver waiting on the ARM7): "Using TLS from
                    // IRQ" and a crash. atexit handlers run newest first, so this one,
                    // registered after the mount, goes straight to libnds's _exit (back
                    // to the menu, or off). Nothing is lost: every store closes its files,
                    // which writes them out. libnds's master branch (November 2026) runs
                    // FIFO messages on a thread instead; drop this once a release has it.
                    std::atexit([] { _exit(0); });
                }
            }
        }
    }
    return state_ == 1;
}

int readFile(const char *name, uint8_t *out, int capacity)
{
    if (!storageAvailable())
        return -1;
    std::FILE *f = std::fopen(pathOf(name).text, "rb");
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
    std::FILE *f = std::fopen(pathOf(name).text, "wb");
    if (!f)
        return false;
    bool ok = std::fwrite(data, 1, size_t(size), f) == size_t(size);
    ok &= std::fflush(f) == 0;
    ok &= std::fclose(f) == 0; // FatFs writes the remaining sectors and the directory entry here
    return ok;
}

bool renameFile(const char *from, const char *to)
{
    return storageAvailable() && std::rename(pathOf(from).text, pathOf(to).text) == 0;
}

bool removeFile(const char *name)
{
    if (!storageAvailable())
        return false;
    errno = 0;
    return std::remove(pathOf(name).text) == 0 || errno == ENOENT;
}

} // namespace platform

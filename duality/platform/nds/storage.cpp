// Save storage on the DSi and DS (platform.h; docs/learning/save-data.html, section 2).
//
// BlocksDS's FAT file system (FatFs) behind the C library: fatInitDefault()
// mounts the DSi's own SD slot ("sd:/") in DSi mode, or a flashcart's card
// through its DLDI driver ("fat:/") on a DS; fatGetDefaultDrive() says which.
// Saves go to <drive>/data/NAME/ (NAME: the Makefile's, platform::gameName).
// Mounting happens on the first call (a game's first save::load), once; it costs
// about 20 KB of RAM for the cache. Without a card it fails, and so does every
// file call afterwards: the game runs without saving. readCardFile and listCardFolder
// read anywhere on the same drive (save/card.h).

#include "duality/platform/platform.h"

#include <fat.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h> // _exit

namespace platform {

namespace {
char dir_[64];  // "sd:/data/catcher/"
char drive_[8]; // "sd:/": the card's root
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
            std::snprintf(drive_, sizeof drive_, "%s", drive);
            char data[24];
            std::snprintf(data, sizeof data, "%sdata", drive);
            int n = std::snprintf(dir_, sizeof dir_, "%sdata/%s/", drive, gameName);
            if (n > 0 && n < int(sizeof dir_) && makeDir(data))
            {
                dir_[n - 1] = '\0'; // mkdir without the final '/'
                const bool ok = makeDir(dir_);
                dir_[n - 1] = '/';
                if (ok)
                    state_ = 1; // the power button's exit: libnds's FIFO thread calls exit()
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

// Files anywhere on the card: paths from its root. A path too long for the buffer fails.
namespace {
bool cardPath(const char *path, char (&out)[256])
{
    const int n = std::snprintf(out, sizeof out, "%s%s", drive_, path);
    return n > 0 && n < int(sizeof out);
}
} // namespace

int readCardFile(const char *path, uint32_t offset, uint8_t *out, int capacity)
{
    char full[256];
    if (!storageAvailable() || !cardPath(path, full))
        return -1;
    std::FILE *f = std::fopen(full, "rb");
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

const char *cardRoot() { return storageAvailable() ? drive_ : ""; }

bool writeCardFile(const char *path, const uint8_t *data, int size)
{
    char full[256], fresh[256];
    if (!storageAvailable() || !cardPath(path, full))
        return false;
    const int n = std::snprintf(fresh, sizeof fresh, "%s.new", full);
    if (n <= 0 || n >= int(sizeof fresh))
        return false;
    std::FILE *f = std::fopen(fresh, "wb");
    if (!f)
        return false;
    bool ok = std::fwrite(data, 1, size_t(size), f) == size_t(size);
    ok &= std::fflush(f) == 0;
    ok &= std::fclose(f) == 0;
    if (!ok)
    {
        std::remove(fresh);
        return false;
    }
    errno = 0;
    if (std::remove(full) != 0 && errno != ENOENT) // FAT's rename won't replace a file
        return false;
    return std::rename(fresh, full) == 0;
}

bool listCardFolder(const char *path, CardEntryFunction each, void *context)
{
    char full[256];
    if (!storageAvailable() || !cardPath(path, full))
        return false;
    DIR *dir = opendir(full);
    if (!dir)
        return false;
    while (dirent *e = readdir(dir))
        if (std::strcmp(e->d_name, ".") != 0 && std::strcmp(e->d_name, "..") != 0)
            each(e->d_name, e->d_type == DT_DIR, context);
    closedir(dir);
    return true;
}

} // namespace platform

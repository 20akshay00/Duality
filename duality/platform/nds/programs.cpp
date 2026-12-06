// Starting another program on the DS / DSi (platform.h, startProgram; os.h, os::startProgram).
//
// The loader TWiLight Menu++ left in RAM does the work (remote/resident_loader.h): it was kept at
// start-up (platform.cpp, init), and here it is pointed at the file and entered. Builds without it
// (no START_PROGRAMS, no debug link) keep no loader and refuse.

#include "duality/platform/platform.h"

#if defined(DL_LINK) || defined(DL_START_PROGRAMS)
#include "duality/platform/nds/remote/resident_loader.h"

#include <fat.h>

#include <cstdio>
#endif

namespace platform {

const char *startProgram(const char *path)
{
#if defined(DL_LINK) || defined(DL_START_PROGRAMS)
    if (!storageAvailable())
        return "no SD card";
    // The loader wants the full path ("sd:/apps/x.nds"): it finds the file by it, and passes it
    // on as the program's argv[0].
    char full[256];
    const int n = std::snprintf(full, sizeof full, "%s%s", fatGetDefaultDrive(), path);
    if (n <= 0 || n >= int(sizeof full))
        return "path too long";
    return remote::startThroughResidentLoader(full, nullptr);
#else
    (void)path;
    return "built without START_PROGRAMS := 1";
#endif
}

} // namespace platform

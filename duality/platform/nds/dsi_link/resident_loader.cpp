// See resident_loader.h.

#if defined(DL_LINK) || defined(DL_START_PROGRAMS)

#include "duality/platform/nds/dsi_link/resident_loader.h"
#include "duality/platform/camera.h"

#include "dsi_link/protocol.h"

#include <nds.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace dsi_link {
namespace {

constexpr u32 BRANCH_OPCODE = 0xEA;            // top byte of an unconditional ARM "b"
constexpr u32 DLDI_MAGIC_WORD = 0xBF8DA5ED;    // first word of a DLDI driver area
constexpr u32 STUB_ARM7_ADDRESS = 0x02FF4000;  // the stub as its own pointers see it
// The stub, the loader and argv must end this many bytes after the stub's start at most: the DSi
// keeps its own data from 0x02FFE000.
constexpr u32 STUB_AREA_BYTES = 0x02FFE000 - STUB_ARM7_ADDRESS;
constexpr u32 DEVKITPRO_SEARCH_BYTES = 4 * 1024; // how far after the stub's header to look
constexpr u32 MAX_ARGV_BYTES = 320;               // argv room needed after the loader: two paths
constexpr u32 MENU_CLUSTER = 0x0FFFFFFF;          // "none": the loader starts sd:/BOOT.NDS (TWiLight)

struct LoaderLayout
{
    const char *name;
    u32 fileCluster, wantDldiPatch, argStart, argSize, dldiOffset, dsiSD, dsiMode;
    u32 initDisc; // 0 = the layout has none
};

constexpr LoaderLayout TWILIGHT_LOADER = {"TWiLight", 1, 3, 4, 5, 6, 7, 8, 2};
constexpr LoaderLayout DEVKITPRO_LOADER = {"devkitPro", 1, 2, 3, 4, 5, 6, 7, 0};

volatile u32 *stubWords()
{
    return reinterpret_cast<volatile u32 *>(__system_bootstub);
}

bool isFlag(u32 value)
{
    return value == 0 || value == 1;
}

// Why there is no loader with this layout at offset bytes into the stub area; nullptr = there is.
const char *loaderMismatch(const LoaderLayout &layout, u32 offset, u32 loaderSize)
{
    if (offset % 4 != 0 || offset + 64 > STUB_AREA_BYTES)
        return "offset outside the area";
    volatile u32 *loader = stubWords() + offset / 4;
    if ((loader[0] >> 24) != BRANCH_OPCODE)
        return "word 0 is not a branch";
    if (layout.initDisc != 0 && !isFlag(loader[layout.initDisc]))
        return "initDisc not 0/1";
    if (!isFlag(loader[layout.wantDldiPatch]))
        return "wantToPatchDLDI not 0/1";
    if (!isFlag(loader[layout.dsiSD]))
        return "dsiSD not 0/1";
    if (!isFlag(loader[layout.dsiMode]))
        return "dsiMode not 0/1";
    u32 argStart = loader[layout.argStart];
    if (argStart < 64 || offset + argStart + MAX_ARGV_BYTES > STUB_AREA_BYTES)
        return "argStart out of range";
    if (loader[layout.argSize] > 1024)
        return "argSize out of range";
    u32 dldiOffset = loader[layout.dldiOffset];
    if (dldiOffset == 0)
        return nullptr; // no DLDI area: TWiLight's DSi loader reads the SD card itself
    if (dldiOffset % 4 != 0 || dldiOffset < 64)
        return "dldiOffset odd or small";
    if (dldiOffset >= loaderSize || offset + dldiOffset + 4 > STUB_AREA_BYTES)
        return "dldiOffset past the loader";
    if (loader[dldiOffset / 4] != DLDI_MAGIC_WORD)
        return "no DLDI marker at dldiOffset";
    return nullptr;
}

bool loaderMatches(const LoaderLayout &layout, u32 offset, u32 loaderSize)
{
    return loaderMismatch(layout, offset, loaderSize) == nullptr;
}

const LoaderLayout *layoutAt(u32 offset, u32 loaderSize)
{
    if (loaderMatches(TWILIGHT_LOADER, offset, loaderSize))
        return &TWILIGHT_LOADER;
    if (loaderMatches(DEVKITPRO_LOADER, offset, loaderSize))
        return &DEVKITPRO_LOADER;
    return nullptr;
}

// Everything inspect finds, plus what start needs to write.
struct FoundLoader
{
    ResidentLoaderReport report;
    const LoaderLayout *layout = nullptr;
    u32 sizeWord = 0; // which stub word holds the loader's size
};

FoundLoader findLoader()
{
    FoundLoader found;
    ResidentLoaderReport &report = found.report;
    // Another program (the menu) wrote this memory: make sure the ARM9's cache holds no older copy.
    DC_FlushRange(__system_bootstub, STUB_AREA_BYTES);

    volatile u32 *stub = stubWords();
    if (__system_bootstub->bootsig != BOOTSIG)
    {
        report.problem = "no loader in RAM (start dlreceive from TWiLight)";
        return found;
    }
    report.stubFound = true;
    for (u32 i = 0; i < 4; i++)
        report.stubWords[i] = stub[2 + i];

    // TWiLight's stub has the loader's address in word 4; devkitPro's has the size there.
    bool word4IsAddress = stub[4] > STUB_ARM7_ADDRESS && stub[4] < STUB_ARM7_ADDRESS + STUB_AREA_BYTES;
    report.stubLayout = word4IsAddress ? "TWiLight" : "devkitPro";
    found.sizeWord = word4IsAddress ? 5 : 4;
    report.loaderSize = stub[found.sizeWord];
    if (report.loaderSize < 64 || report.loaderSize > STUB_AREA_BYTES)
    {
        report.problem = "loader size out of range";
        return found;
    }

    if (word4IsAddress)
    {
        u32 offset = stub[4] - STUB_ARM7_ADDRESS;
        found.layout = layoutAt(offset, report.loaderSize);
        report.loaderOffset = offset;
    }
    else
    {
        for (u32 offset = 20; offset < 20 + DEVKITPRO_SEARCH_BYTES && !found.layout; offset += 4)
        {
            found.layout = layoutAt(offset, report.loaderSize);
            if (found.layout)
                report.loaderOffset = offset;
        }
    }
    if (report.loaderOffset != 0)
        for (u32 i = 0; i < 9; i++)
            report.header[i] = stub[report.loaderOffset / 4 + i];
    if (!found.layout)
    {
        report.problem = "loader header not recognised";
        if (word4IsAddress)
        {
            report.twilightMismatch = loaderMismatch(TWILIGHT_LOADER, report.loaderOffset,
                                                     report.loaderSize);
            u32 dldiOffset = report.header[TWILIGHT_LOADER.dldiOffset];
            if (dldiOffset % 4 == 0 && report.loaderOffset + dldiOffset + 8 <= STUB_AREA_BYTES)
            {
                report.atDldiOffset[0] = stub[(report.loaderOffset + dldiOffset) / 4];
                report.atDldiOffset[1] = stub[(report.loaderOffset + dldiOffset) / 4 + 1];
            }
        }
        return found;
    }
    report.loaderLayout = found.layout->name;
    report.fileCluster = report.header[found.layout->fileCluster];
    if (report.loaderOffset + report.loaderSize > STUB_AREA_BYTES)
        report.problem = "loader runs past its area";
    return found;
}

// The stub and loader as they were at start (keepResidentLoader), and where things are in them.
u32 keptArea[STUB_AREA_BYTES / 4];
u32 keptBytes = 0;
FoundLoader keptLoader;

} // namespace

ResidentLoaderReport inspectResidentLoader()
{
    return findLoader().report;
}

bool keepResidentLoader()
{
    FoundLoader found = findLoader();
    if (found.report.problem)
        return false;
    keptLoader = found;
    keptBytes = (found.report.loaderOffset + found.report.loaderSize + 3) & ~3u;
    volatile u32 *stub = stubWords();
    for (u32 i = 0; i < keptBytes / 4; i++)
        keptArea[i] = stub[i];
    return true;
}

u32 firstClusterOf(const char *path)
{
    // BlocksDS's stat sets st_ino to the file's first FAT cluster (fno.fclust).
    struct stat info;
    if (stat(path, &info) != 0)
        return 0;
    return u32(info.st_ino);
}

const char *pointResidentLoaderAt(const char *path, const char *returnPath)
{
    if (keptBytes == 0)
        return "no loader was kept at start";
    const FoundLoader &found = keptLoader;
    const LoaderLayout &layout = *found.layout;
    u32 *loader = keptArea + found.report.loaderOffset / 4;

    // argv: the file's own path (BlocksDS reads NitroFS from it), then "--return-to=..." if
    // asked. Strings are packed one after another, each with its NUL; argSize counts every byte.
    // The menu gets no argv at all (argSize 0), as TWiLight left it.
    char argv[MAX_ARGV_BYTES] = {};
    u32 argBytes = 0;
    u32 cluster = MENU_CLUSTER;
    if (path)
    {
        cluster = firstClusterOf(path);
        if (cluster < 2)
            return "file to start not found on the SD card";
        int written = snprintf(argv, sizeof argv, "%s", path);
        argBytes = u32(written) + 1;
        if (argBytes >= sizeof argv)
            return "path too long for argv";
        if (returnPath)
        {
            written = snprintf(argv + argBytes, sizeof argv - argBytes, "%s%s",
                               dsi_link::RETURN_TO_ARGUMENT, returnPath);
            argBytes += u32(written) + 1;
        }
        if (argBytes > sizeof argv)
            return "paths too long for argv";
    }
    u32 argStart = (loader[layout.argStart] + 3) & ~3u;
    u32 argWords = (argBytes + 3) / 4;
    u32 loaderEnd = argStart + argWords * 4;
    if (argStart < 64 || found.report.loaderOffset + loaderEnd > STUB_AREA_BYTES)
        return "no room for argv after the loader";

    // Change the kept copy, then write all of it back (the live RAM may have been touched).
    u32 packed[MAX_ARGV_BYTES / 4] = {};
    memcpy(packed, argv, argBytes);
    for (u32 i = 0; i < argWords; i++)
        loader[argStart / 4 + i] = packed[i];
    loader[layout.argStart] = argStart;
    loader[layout.argSize] = argBytes;
    loader[layout.fileCluster] = cluster;
    u32 newSize = loaderEnd > found.report.loaderSize ? loaderEnd : found.report.loaderSize;
    keptArea[found.sizeWord] = newSize;
    u32 writeBytes = found.report.loaderOffset + newSize;
    keptBytes = writeBytes > keptBytes ? writeBytes : keptBytes;

    // With interrupts off, so nothing reads a half-written loader. The ARM9 later copies the
    // loader to VRAM after switching its memory protection off: push the writes out of the cache.
    const u32 interrupts = REG_IME;
    REG_IME = 0;
    volatile u32 *stub = stubWords();
    for (u32 i = 0; i < writeBytes / 4; i++)
        stub[i] = keptArea[i];
    DC_FlushRange(__system_bootstub, STUB_AREA_BYTES);
    REG_IME = interrupts;
    return nullptr;
}

const char *startThroughResidentLoader(const char *path, const char *returnPath)
{
    if (const char *problem = pointResidentLoaderAt(path, returnPath))
        return problem;
    platform::stopCamera(); // its next picture would be written over the new program
    // _exit, not exit: no cleanup handlers, which might wait for interrupts. libnds's _exit jumps
    // into the stub's arm9reboot, which starts the loader, which starts path.
    REG_IME = 0;
    // Whatever the program wrote to RAM for the next one (TWiLight's flags at 0x02000000, say)
    // must leave the cache: the loader resets the ARM9 without writing it back.
    DC_FlushAll();
    _exit(0);
}

} // namespace dsi_link

#endif // DL_LINK || DL_START_PROGRAMS

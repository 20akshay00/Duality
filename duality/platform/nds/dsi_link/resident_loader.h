// The loader TWiLight Menu++ leaves in RAM, used to start a received build and to return to dlreceive
// (steps R2-R3 of docs/learning/remote-run.html), and by os::startProgram (nds/programs.cpp). Built with
// DL_LINK (dlreceive and debug builds) or DL_START_PROGRAMS (a game's START_PROGRAMS := 1).
//
// When TWiLight (or the homebrew menu) starts a homebrew program, it leaves two things in main RAM
// so the program can return to the menu: a "bootstub" at 0x02FF4000 and the loader that starts .nds
// files. Quitting a program (exit(0)) jumps into the stub, which copies the loader to VRAM and runs
// it on the ARM7; the loader resets the DS, reads one file from the SD card by its first FAT cluster
// and starts it. TWiLight leaves the cluster unset (0x0FFFFFFF), which makes the loader fall back to
// sd:/BOOT.NDS, i.e. TWiLight itself.
//
// To start run.nds instead, we set that cluster and the argv in the loader's header, then exit.
// The stub and the loader survive in RAM into the program the loader starts (TWiLight's loader
// clears main RAM only below 0x02FF4000, bootloader_app/source/boot.c, resetMemory_ARM7), so a
// debug build can point it again: back at dlreceive, or at the next build it received.
// Nothing is written to NAND or to the SD card; powering off forgets the change. Duality ships no
// loader of its own (the loaders are GPL; this follows their header layout, copying no code).
//
// Stub layouts, after the 8-byte signature "bootstub" (word = 4 bytes, counted from the stub start):
//   TWiLight (universal/bootstub/bootstub.s): 2 arm9reboot, 3 arm7reboot, 4 loader address, 5 size
//   devkitPro (nds-hb-menu, libnds's struct __bootstub): 2 arm9reboot, 3 arm7reboot, 4 size; the
//   loader follows the stub's code.
// The stub copies only `size` bytes of the loader, so argv is written where the header's argStart
// says and the size grows to cover it.
//
// Loader header layouts (word 0 is a branch, "b startUp", top byte 0xEA):
//   word                TWiLight   devkitPro
//   storedFileCluster      1           1
//   initDisc               2           -
//   wantToPatchDLDI        3           2
//   argStart               4           3     offset of the argv strings from the loader's start
//   argSize                5           4     bytes of argv, NUL terminators included
//   dldiOffset             6           5     where the DLDI area starts (its first word 0xBF8DA5ED);
//                                            0 = none (TWiLight's DSi loader reads the SD itself)
//   dsiSD                  7           6
//   dsiMode                8           7
// TWiLight's has a few more words of its own after these (four on the owner's DSi: word 0 is
// EA00000C, a branch to byte 56). A layout is accepted only if its flag words are 0 or 1, argStart
// and argSize are in range, and the DLDI marker sits where a nonzero dldiOffset says; anything
// else is refused.
// Measured on the owner's DSi (TWiLight Menu++): EA00000C 0FFFFFFF 1 0 00003590 0 0 1 1, with a
// loader size of 0x3310: argStart lies past the copied bytes (the loader's zeroed data comes first).

#pragma once

#include <nds/ndstypes.h>

namespace dsi_link {

struct ResidentLoaderReport
{
    bool stubFound = false;        // the "bootstub" signature is there
    const char *stubLayout = "";   // "TWiLight" or "devkitPro"
    const char *loaderLayout = ""; // "TWiLight" or "devkitPro"; "" = not recognised
    u32 stubWords[4] = {};         // the stub's words 2..5, raw
    u32 loaderSize = 0;            // bytes of loader (and argv) the stub copies
    u32 loaderOffset = 0;          // from the stub's start; 0 = not found
    u32 header[9] = {};            // the loader's first nine words
    u32 fileCluster = 0;           // the cluster the loader starts now (0x0FFFFFFF = BOOT.NDS)
    const char *problem = nullptr; // why the loader can't be used; nullptr = it can
    // When a TWiLight stub's loader isn't recognised: the first check that failed, and the two
    // words where its DLDI area should start.
    const char *twilightMismatch = nullptr;
    u32 atDldiOffset[2] = {};
};

// Reads the stub and the loader header. Writes nothing.
ResidentLoaderReport inspectResidentLoader();

// The loader's RAM lies under the ARM9's DTCM (BlocksDS maps it at 0x02FF4000; libnds reaches the
// RAM through a mirror). The stub and loader are copied away first thing, and only that copy is
// checked and changed; it is written back when the loader's target changes.
// Returns false when there is no usable loader to keep.
bool keepResidentLoader();

// The first FAT cluster of a file (BlocksDS's stat gives it as st_ino). 0 if the file is missing.
u32 firstClusterOf(const char *path);

// What the loader starts when this program quits:
//   path        the .nds to start; nullptr = the menu (cluster 0x0FFFFFFF: TWiLight's BOOT.NDS)
//   returnPath  nullptr, or a path given to the started program as "--return-to=<returnPath>"
//               (dsi_link/protocol.h, RETURN_TO_ARGUMENT); argv[0] is always path itself.
// Writes the kept copy back to RAM; nothing else changes until the program quits (exit, the
// power button). Returns nullptr on success, else why not.
const char *pointResidentLoaderAt(const char *path, const char *returnPath);

// pointResidentLoaderAt, then quits into the loader at once. Returns only when that isn't
// possible, with the reason. Shut Wi-Fi down first.
const char *startThroughResidentLoader(const char *path, const char *returnPath);

} // namespace dsi_link

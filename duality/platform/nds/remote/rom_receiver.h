// Receiving a build onto the SD card (link/protocol.h, "Rom"). Built with DL_LINK only.
//
// A build is saved in three moves so a battery dying at any instant leaves a whole build behind:
//   1. receive into run.nds.part, then read it back and check its CRC-32;
//   2. rename run.nds to run.nds.old, and run.nds.part to run.nds;
//   3. delete run.nds.old.
// At start, a run.nds.old with no run.nds means step 2 was cut short: it is renamed back.
// (FAT can't rename over an existing file, so the swap needs the .old step.)
// It writes only to sd:/duality/ on the SD card, never to NAND.

#pragma once

#include "link/protocol.h"

#include <nds/ndstypes.h>

namespace remote {

// Makes sd:/duality/ and undoes a swap cut short. Needs the SD card mounted (fatInitDefault).
// True when run.nds.old had to be renamed back.
bool prepareRomFolder();

// The code is made once and kept on the SD card (PAIRING_PATH), so the PC pairs once per DSi.
u32 loadOrMakePairingCode();

// Called with the bytes received so far, as they arrive.
using RomProgress = void (*)(u32 have, u32 total);

// Receives the build announced by `header` (already read, its magic ROM_MAGIC) on a connected,
// non-blocking socket, answering the PC as protocol.h says. Returns nullptr when run.nds is the
// new build, else why not (a few words, for the screen and the log).
const char *receiveRom(int socketId, const ConnectionHeader &header, u32 pairingCode, RomProgress progress);

} // namespace remote

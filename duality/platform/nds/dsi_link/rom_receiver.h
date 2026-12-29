// Receiving a build onto the SD card (dsi_link/protocol.h, "Rom"). Built with DL_LINK only.
//
// A build is saved in three moves so a battery dying at any instant leaves a whole build behind:
//   1. receive into run.nds.part, then read it back and check its CRC-32;
//   2. rename run.nds to run.nds.old, and run.nds.part to run.nds;
//   3. delete run.nds.old.
// At start, a run.nds.old with no run.nds means step 2 was cut short: it is renamed back.
// (FAT can't rename over an existing file, so the swap needs the .old step.)
// It writes only to sd:/duality/ on the SD card, never to NAND.
//
// The work goes in steps, each given a time budget (step()), so a program can keep drawing frames
// while a build arrives: dlreceive gives each frame's step most of the frame and shows a live progress
// bar (docs/learning/remote-run.html, R3b). A budget of 0 means "until done", as debug games receive.

#pragma once

#include "dsi_link/protocol.h"

#include <nds/ndstypes.h>

#include <cstdio>

namespace dsi_link {

// Makes sd:/duality/ and undoes a swap cut short. Needs the SD card mounted (fatInitDefault).
// True when run.nds.old had to be renamed back.
bool prepareRomFolder();

// The code is made once and kept on the SD card (PAIRING_PATH), so the PC pairs once per DSi.
u32 loadOrMakePairingCode();

class RomReceiver
{
public:
    enum class Stage
    {
        Idle,      // nothing begun, or the last one finished (done() or failure())
        Receiving, // bytes arriving into run.nds.part
        Checking,  // reading run.nds.part back from the SD card
    };

    // Starts on the build announced by `header` (already read, its magic ROM_MAGIC), on a
    // connected, non-blocking socket. Returns nullptr when it has begun (the PC was told "go"),
    // else why not (the PC was told too).
    const char *begin(int socketId, const ConnectionHeader &header, u32 pairingCode);

    // Works for at most `budgetMicros` (0: until finished). Returns true when finished: then
    // failure() is nullptr when run.nds is the new build, else why not (the PC was told either way).
    bool step(u32 budgetMicros);

    Stage stage() const { return stage_; }
    u32 have() const { return have_; }     // bytes received
    u32 checked() const { return checked_; } // bytes read back
    u32 total() const { return total_; }
    const char *failure() const { return failure_; }

private:
    void stepReceiving(u32 startTicks, u32 budgetMicros);
    void stepChecking(u32 startTicks, u32 budgetMicros);
    void finishReceiving();
    void finishChecking();
    void fail(const char *why);

    Stage stage_ = Stage::Idle;
    int socket_ = -1;
    FILE *file_ = nullptr;
    u32 total_ = 0, have_ = 0, fill_ = 0, checked_ = 0;
    u32 crc_ = 0, expectedCrc_ = 0;
    bool written_ = true;
    long lastByteAt_ = 0; // time() seconds
    const char *failure_ = nullptr;
};

} // namespace dsi_link

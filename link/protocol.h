// The link between the PC and a DSi over Wi-Fi (docs/remote-run.html, "The link").
// Shared by the receiver (link/receiver, on the DSi) and the sender (link/sender.cpp, on the PC).
//
// Find (UDP, port LINK_UDP_PORT):
//   PC broadcasts  "duality-find 1"
//   DSi answers    "duality-hello 1 <mac> <name>"   (to the asker, by unicast)
//   <mac> is 12 hex digits and never changes, unlike the DSi's address; the PC keys its
//   pairing codes by it. <name> is the console owner's name from the DSi's settings (ASCII,
//   other characters become '?'). The pairing code is NOT in the answer: anyone on the
//   network hears it.
//
// Rom (TCP, port LINK_TCP_PORT): the PC connects and sends a RomHeader, then waits for a line:
//   "go\n"            send the bytes
//   "error <why>\n"   and the DSi closes (wrong pairing code, too big, SD card not writable)
// After the bytes the DSi checks the checksum of what it received and of what it reads back from
// the SD card, and answers "ok\n" or "error <why>\n". Only after "ok" is the build sd:/duality/run.nds.

#pragma once

#include <cstdint>

namespace remote {

constexpr uint16_t LINK_UDP_PORT = 21100;
constexpr uint16_t LINK_TCP_PORT = 21101;
constexpr uint32_t LINK_VERSION = 1;

constexpr char FIND_PREFIX[] = "duality-find";
constexpr char HELLO_PREFIX[] = "duality-hello";

constexpr uint32_t ROM_MAGIC = 0x4D524C44; // "DLRM" in memory (little-endian)
constexpr uint32_t MAX_ROM_BYTES = 32u * 1024 * 1024;

// Every field little-endian, as both the DS and x86 PCs store them.
struct RomHeader
{
    uint32_t magic;       // ROM_MAGIC
    uint32_t version;     // LINK_VERSION
    uint32_t pairingCode; // the 4-digit number the DSi shows
    uint32_t size;        // bytes of the .nds file that follow
    uint32_t crc32;       // of those bytes (core::crc32)
};
static_assert(sizeof(RomHeader) == 20);

// Where the receiver keeps things on the SD card.
constexpr char DIRECTORY[] = "sd:/duality";
constexpr char ROM_PATH[] = "sd:/duality/run.nds";
constexpr char PART_PATH[] = "sd:/duality/run.nds.part"; // being received
constexpr char OLD_PATH[] = "sd:/duality/run.nds.old";   // the previous build, during the swap
constexpr char PAIRING_PATH[] = "sd:/duality/pairing.txt";

} // namespace remote

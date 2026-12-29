// The link between the PC and a DSi over Wi-Fi (docs/learning/remote-run.html, "The link").
// Shared by the DSi side (duality/platform/nds/dsi_link/: dlreceive and every debug build) and the PC
// side (dsi_link/send/sender.cpp, dsi_link/send/dsi_watcher.cpp).
//
// Find (UDP, port LINK_UDP_PORT):
//   PC broadcasts  "duality-find 2"
//   DSi answers    "duality-hello 2 <mac> <name>"   (to the asker, by unicast)
//   <mac> is 12 hex digits and never changes, unlike the DSi's address; the PC keys its
//   pairing codes by it. <name> is the console owner's name from the DSi's settings (ASCII,
//   other characters become '?'). The pairing code is NOT in the answer: anyone on the
//   network hears it.
//
// TCP (port LINK_TCP_PORT): the PC connects and sends a ConnectionHeader. Its magic says which of
// three things it wants, and the DSi answers with a line either way:
//
//   Rom    "go\n"            send the bytes
//          "error <why>\n"   and the DSi closes (wrong pairing code, too big, SD card not writable)
//          After the bytes the DSi checks the checksum of what it received and of what it reads
//          back from the SD card, and answers "ok\n" or "error <why>\n". Only after "ok" is the
//          build sd:/duality/run.nds; the DSi then starts it.
//
//   Watch  "watching\n"      then messages, DSi -> PC, until either side closes:
//          "error <why>\n"   a MessageHeader, then `bytes` bytes of payload (WatchKind below).
//          One watcher at a time: a second Watch takes over, and the first gets Replaced.
//          Something goes out at least once a second (Alive when there's nothing else), so the
//          PC knows the DSi is gone when a few seconds pass in silence.
//
//   Quit   "ok\n"            the game quits, as L+R+START+SELECT does (back to dlreceive), and closes
//          "error <why>\n"   (dlreceive itself: nothing to quit)

#pragma once

#include <cstdint>
#include <cstring>

namespace dsi_link {

constexpr uint16_t LINK_UDP_PORT = 21100;
constexpr uint16_t LINK_TCP_PORT = 21101;
constexpr uint32_t LINK_VERSION = 3; // 2: Watch (R3); 3: Quit (R5)

constexpr char FIND_PREFIX[] = "duality-find";
constexpr char HELLO_PREFIX[] = "duality-hello";

constexpr uint32_t ROM_MAGIC = 0x4D524C44;   // "DLRM" in memory (little-endian)
constexpr uint32_t WATCH_MAGIC = 0x54574C44; // "DLWT"
constexpr uint32_t QUIT_MAGIC = 0x54514C44;  // "DLQT"
// The receiver's Program name (dsi_link/receive/project.json "name"): no game is running.
constexpr char RECEIVER_PROGRAM[] = "dlreceive";
constexpr uint32_t MAX_ROM_BYTES = 32u * 1024 * 1024;

// Every field little-endian, as both the DS and x86 PCs store them.
struct ConnectionHeader
{
    uint32_t magic;       // ROM_MAGIC, WATCH_MAGIC or QUIT_MAGIC
    uint32_t version;     // LINK_VERSION
    uint32_t pairingCode; // the 4-digit number the DSi shows
    uint32_t romSize;     // Rom: bytes of the .nds file that follow; otherwise 0
    uint32_t romCrc32;    // Rom: of those bytes (core::crc32); otherwise 0
};
static_assert(sizeof(ConnectionHeader) == 20);

// ---- Watch messages ---------------------------------------------------------------------------

enum class WatchKind : uint8_t
{
    Alive = 0,    // nothing to say; no payload
    Program = 1,  // text: which program is talking ("dlreceive", or the game's name); sent first
    Log = 2,      // text: one debug::log line, no newline
    Panic = 3,    // text: "file\nline\nmessage" (core::panic); the game has stopped
    Frames = 4,   // a FramesReport, once a second
    Dropped = 5,  // text: how many log lines didn't fit the DSi's queue and were lost
    Replaced = 6, // no payload: another watcher took over; don't reconnect
};

struct MessageHeader
{
    uint8_t kind; // WatchKind
    uint8_t unused;
    uint16_t bytes; // of payload, at most MAX_MESSAGE_BYTES
};
static_assert(sizeof(MessageHeader) == 4);
constexpr uint32_t MAX_MESSAGE_BYTES = 512;

// One second of a running game (duality/frame_watch.h, measured on the console).
struct FramesReport
{
    uint16_t frames;         // presented in this second
    uint16_t dropped;        // VBlanks that showed an old picture
    uint32_t meanMicros;     // CPU time per frame (the frame's stages), on average
    uint32_t slowestMicros;  // the slowest frame's
    uint32_t linkMicros;     // the link's own work per frame, on average (part of meanMicros' wait)
    uint16_t polygons;       // in the last 3D picture (0 without 3D)
    uint16_t vertices;
};
static_assert(sizeof(FramesReport) == 20);

// Writes one message (header + payload) into `out`, which must hold sizeof(MessageHeader) + bytes.
// Returns the bytes written; a payload over MAX_MESSAGE_BYTES is cut to it.
inline uint32_t encodeMessage(WatchKind kind, const void *payload, uint32_t bytes, uint8_t *out)
{
    if (bytes > MAX_MESSAGE_BYTES)
        bytes = MAX_MESSAGE_BYTES;
    MessageHeader header = {uint8_t(kind), 0, uint16_t(bytes)};
    std::memcpy(out, &header, sizeof header);
    if (bytes != 0)
        std::memcpy(out + sizeof header, payload, bytes);
    return uint32_t(sizeof header) + bytes;
}

// ---- Where the DSi keeps things on the SD card ------------------------------------------------

constexpr char DIRECTORY[] = "sd:/duality";
constexpr char ROM_PATH[] = "sd:/duality/run.nds";
constexpr char PART_PATH[] = "sd:/duality/run.nds.part"; // being received
constexpr char OLD_PATH[] = "sd:/duality/run.nds.old";   // the previous build, during the swap
constexpr char PAIRING_PATH[] = "sd:/duality/pairing.txt";

// The argument dlreceive gives a build it starts: "--return-to=<dlreceive's path>". A debug build that
// finds it points TWiLight's loader back at dlreceive, so quitting the build lands in dlreceive.
constexpr char RETURN_TO_ARGUMENT[] = "--return-to=";

} // namespace dsi_link

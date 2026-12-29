// What the Wi-Fi link to the PC is doing, for a screen that shows it (docs/learning/remote-run.html):
// dlreceive's (dsi_link/receive), and any debug build that wants to. Plain data, on every platform:
//
//   - DS / DSi: the link (platform/nds/dsi_link/debug_link.cpp) writes it once a frame, in builds
//     that have the link (DEBUG=1, and dlreceive); in others it stays "not present";
//   - PC host: made-up values (platform/pc), so a screen can be laid out with `run pc`.
//
// A screen also asks the link to act (request()): it acts at the next frame.
//
//     const dsi_link::Status &link = dsi_link::status();
//     code->text = link.pairingCodeText;
//     if (input::pressed("run")) dsi_link::request(dsi_link::Request::RunLastBuild);

#pragma once

#include <cstdint>

namespace dsi_link {

constexpr int EVENT_LINES = 5;  // the newest events kept
constexpr int EVENT_CHARS = 40; // a line's length, at most (longer ones are cut)

struct Status
{
    bool present = false;        // this build has the link
    bool standIn = false;        // made-up values (the PC host)
    bool connected = false;      // joined the access point, with an address
    char wifiText[24] = "off";   // the radio's state in words ("searching", "connected")
    char addressText[16] = "-";  // the DSi's IPv4 address, or "-"
    char ownerName[11] = "";     // the console's owner, as the PC's Find hears it
    char pairingCodeText[5] = "----"; // the code the PC sends with every connection
    bool watched = false;        // a PC is watching (its Output gets this program's lines)
    bool lastBuildSaved = false; // sd:/duality/run.nds exists
    uint32_t buildsReceived = 0;
    char lastResult[33] = "none yet"; // of the last build sent

    // A build arriving: received bytes, then the read-back check from the SD card.
    bool receiving = false, checking = false;
    uint32_t receivedBytes = 0, checkedBytes = 0, totalBytes = 0;

    // The newest events, oldest first; eventSerial counts every event ever added (redraw when it
    // changes).
    char events[EVENT_LINES][EVENT_CHARS + 1] = {};
    int eventCount = 0;
    uint32_t eventSerial = 0;
};

const Status &status();

enum class Request
{
    None,
    RunLastBuild, // start sd:/duality/run.nds (quitting it comes back here)
    QuitToMenu,   // quit to the menu that started this program (TWiLight Menu++)
};

// Asks the link to act at its next frame (the newest request wins).
void request(Request what);

// --- For the platform layer --------------------------------------------------------------------

Status &writableStatus();
void addEvent(const char *line);
Request takeRequest(); // the waiting request, cleared

} // namespace dsi_link

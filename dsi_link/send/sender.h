// The PC side of the link (docs/learning/remote-run.html): find DSis running the receiver, and send them a
// build. Used by tools/dlsend and the editor's Play target (step R5), on
// Windows, Linux and macOS (dsi_link/send/pc_socket.h). Messages are in dsi_link/protocol.h.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace dsi_link {

struct FoundDsi
{
    std::string address;   // IPv4, dotted; changes at every connection
    std::string mac;       // 12 hex digits; stays the same
    std::string ownerName; // from the DSi's settings
    uint32_t linkVersion = 0;
};

// Broadcasts Find on every IPv4 network the PC is on and collects the answers for `waitMillis`.
// Asking (rather than listening for the DSi) needs no firewall rule: Windows lets an answer to the
// PC's own broadcast in. On failure, returns nothing and sets `error`.
std::vector<FoundDsi> findDsis(int waitMillis, std::string &error);

// Sends `rom` to the receiver at `address`. `progress(sent, total)` is called as bytes go out.
// Returns "" on success, else what went wrong (the DSi's own words when it said why).
std::string sendRom(const std::string &address, uint32_t pairingCode,
                    const std::vector<uint8_t> &rom,
                    const std::function<void(uint32_t, uint32_t)> &progress);

// Asks the game running on the DSi at `address` to quit (back to dlreceive). Returns "" when the DSi
// said yes, else why not (the DSi's own words: dlreceive has nothing to quit).
std::string sendQuit(const std::string &address, uint32_t pairingCode);

// The pairing codes typed so far, one per DSi (by MAC), in duality/paired-dsi.txt beside the editor's settings
// (%APPDATA% on Windows, ~/.local/share on Linux, ~/Library/Application Support on macOS).
// loadPairingCode returns 0 when the DSi has never been paired.
uint32_t loadPairingCode(const std::string &mac);
void savePairingCode(const std::string &mac, uint32_t code);

} // namespace dsi_link

// The PC side of the link: see sender.h.

#include "dsi_link/send/sender.h"

#include "duality/core/hash.h"
#include "dsi_link/send/pc_socket.h"
#include "dsi_link/protocol.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace dsi_link {

namespace {

std::string addressText(const in_addr &address)
{
    char text[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &address, text, sizeof text);
    return text;
}

std::filesystem::path pairingFile()
{
    // Beside the editor's settings (SDL_GetPrefPath's folders), so one folder holds duality's files.
    namespace fs = std::filesystem;
    auto fromEnvironment = [](const char *name) { const char *v = std::getenv(name); return v && *v ? fs::path(v) : fs::path(); };
#if defined(_WIN32)
    fs::path base = fromEnvironment("APPDATA");
#elif defined(__APPLE__)
    fs::path base = fromEnvironment("HOME") / "Library" / "Application Support";
#else
    fs::path base = fromEnvironment("XDG_DATA_HOME");
    if (base.empty())
        base = fromEnvironment("HOME") / ".local" / "share";
#endif
    return (base.empty() ? fs::path(".") : base) / "duality" / "paired-dsi.txt";
}

std::map<std::string, uint32_t> readPairingCodes()
{
    std::map<std::string, uint32_t> codes;
    std::ifstream file(pairingFile());
    std::string mac;
    uint32_t code;
    while (file >> mac >> code)
        codes[mac] = code;
    return codes;
}

} // namespace

std::vector<FoundDsi> findDsis(int waitMillis, std::string &error)
{
    std::vector<FoundDsi> found;
    if (!startSockets())
    {
        error = "the network sockets didn't start";
        return found;
    }
    SocketHandle udp(openSocket(SOCK_DGRAM, IPPROTO_UDP));
    if (udp.id == NO_SOCKET)
    {
        error = lastSocketError("socket");
        return found;
    }
    int yes = 1;
    setsockopt(udp.id, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&yes), sizeof yes);

    std::string question = std::string(FIND_PREFIX) + " " + std::to_string(LINK_VERSION);
    std::vector<in_addr> targets = broadcastAddresses();
    if (targets.empty())
    {
        error = "the PC is on no IPv4 network";
        return found;
    }
    for (const in_addr &target : targets)
    {
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(LINK_UDP_PORT);
        to.sin_addr = target;
        sendto(udp.id, question.data(), int(question.size()), 0, reinterpret_cast<sockaddr *>(&to),
               sizeof to);
    }

    // Collect answers until the time is up; a DSi may answer twice if two networks reach it.
    using Clock = std::chrono::steady_clock;
    const Clock::time_point deadline = Clock::now() + std::chrono::milliseconds(waitMillis);
    for (;;)
    {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (left <= 0)
            break;
        setReceiveTimeout(udp.id, (unsigned long)left);
        char buffer[128];
        sockaddr_in from = {};
        socklen_t fromLength = sizeof from;
        int received = recvfrom(udp.id, buffer, sizeof buffer - 1, 0,
                                reinterpret_cast<sockaddr *>(&from), &fromLength);
        if (received <= 0)
            break; // timeout (or the network went away)
        buffer[received] = 0;

        std::istringstream words(buffer);
        std::string prefix;
        FoundDsi dsi;
        words >> prefix >> dsi.linkVersion >> dsi.mac;
        std::getline(words >> std::ws, dsi.ownerName);
        if (prefix != HELLO_PREFIX || dsi.mac.size() != 12)
            continue;
        dsi.address = addressText(from.sin_addr);
        bool seen = false;
        for (const FoundDsi &other : found)
            seen = seen || other.mac == dsi.mac;
        if (!seen)
            found.push_back(dsi);
    }
    return found;
}

std::string sendRom(const std::string &address, uint32_t pairingCode,
                    const std::vector<uint8_t> &rom,
                    const std::function<void(uint32_t, uint32_t)> &progress)
{
    if (!startSockets())
        return "the network sockets didn't start";
    if (rom.empty() || rom.size() > MAX_ROM_BYTES)
        return "the ROM is empty or larger than 32 MB";

    SocketHandle tcp(openSocket(SOCK_STREAM, IPPROTO_TCP));
    if (tcp.id == NO_SOCKET)
        return lastSocketError("socket");
    if (std::string problem = connectWithTimeout(tcp.id, address, LINK_TCP_PORT, 3000); !problem.empty())
        return problem;

    ConnectionHeader header;
    header.magic = ROM_MAGIC;
    header.version = LINK_VERSION;
    header.pairingCode = pairingCode;
    header.romSize = uint32_t(rom.size());
    header.romCrc32 = core::crc32(rom.data(), header.romSize);
    if (sendBytes(tcp.id, &header, sizeof header) != int(sizeof header))
        return lastSocketError("send");

    std::string line;
    setReceiveTimeout(tcp.id, 10000);
    if (!receiveLine(tcp.id, line))
        return "the DSi didn't answer the header";
    if (line != "go")
        return line.rfind("error ", 0) == 0 ? line.substr(6) : "unexpected answer: " + line;

    constexpr uint32_t CHUNK = 16 * 1024;
    for (uint32_t sent = 0; sent < header.romSize;)
    {
        int length = int(std::min(CHUNK, header.romSize - sent));
        int put = sendBytes(tcp.id, rom.data() + sent, length);
        if (put <= 0)
            return lastSocketError("send");
        sent += uint32_t(put);
        if (progress)
            progress(sent, header.romSize);
    }

    // The DSi reads the file back from its SD card before answering: allow for a slow card.
    setReceiveTimeout(tcp.id, 60000);
    if (!receiveLine(tcp.id, line))
        return "the DSi didn't confirm the build";
    if (line == "ok")
        return "";
    return line.rfind("error ", 0) == 0 ? line.substr(6) : "unexpected answer: " + line;
}

std::string sendQuit(const std::string &address, uint32_t pairingCode)
{
    if (!startSockets())
        return "the network sockets didn't start";
    SocketHandle tcp(openSocket(SOCK_STREAM, IPPROTO_TCP));
    if (tcp.id == NO_SOCKET)
        return lastSocketError("socket");
    if (std::string problem = connectWithTimeout(tcp.id, address, LINK_TCP_PORT, 3000); !problem.empty())
        return problem;
    const ConnectionHeader header = {QUIT_MAGIC, LINK_VERSION, pairingCode, 0, 0};
    if (sendBytes(tcp.id, &header, sizeof header) != int(sizeof header))
        return lastSocketError("send");
    std::string line;
    setReceiveTimeout(tcp.id, 5000);
    if (!receiveLine(tcp.id, line))
        return "the DSi didn't answer";
    if (line == "ok")
        return "";
    return line.rfind("error ", 0) == 0 ? line.substr(6) : "unexpected answer: " + line;
}

uint32_t loadPairingCode(const std::string &mac)
{
    auto codes = readPairingCodes();
    auto found = codes.find(mac);
    return found == codes.end() ? 0 : found->second;
}

void savePairingCode(const std::string &mac, uint32_t code)
{
    auto codes = readPairingCodes();
    codes[mac] = code;
    std::error_code ignored;
    std::filesystem::create_directories(pairingFile().parent_path(), ignored);
    std::ofstream file(pairingFile());
    for (const auto &[eachMac, eachCode] : codes)
        file << eachMac << ' ' << eachCode << '\n';
}

} // namespace dsi_link

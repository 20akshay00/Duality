// The PC side of the link: see sender.h.

#include "link/sender.h"

#include "duality/core/hash.h"
#include "link/protocol.h"

#ifndef _WIN32
#error "link/sender.cpp uses Winsock; other systems aren't supported yet."
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace remote {

namespace {

// Winsock must be started once per program before any socket call.
bool startWinsock()
{
    static bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
}

// Closes a socket when it goes out of scope.
struct SocketHandle
{
    SOCKET id = INVALID_SOCKET;
    explicit SocketHandle(SOCKET socketId) : id(socketId) {}
    ~SocketHandle()
    {
        if (id != INVALID_SOCKET)
            closesocket(id);
    }
    SocketHandle(const SocketHandle &) = delete;
    SocketHandle &operator=(const SocketHandle &) = delete;
};

std::string lastSocketError(const char *what)
{
    return std::string(what) + " failed (Winsock error " + std::to_string(WSAGetLastError()) + ")";
}

// The broadcast address of each IPv4 network the PC is on (address | ~mask), e.g. the Mobile
// Hotspot's 192.168.137.255. One limited broadcast (255.255.255.255) would leave by one adapter
// only, which may not be the hotspot's.
std::vector<in_addr> broadcastAddresses()
{
    std::vector<in_addr> result;
    ULONG size = 16 * 1024;
    std::vector<uint8_t> buffer(size);
    auto *adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size) == ERROR_BUFFER_OVERFLOW)
    {
        buffer.resize(size);
        adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data());
        if (GetAdaptersAddresses(AF_INET, flags, nullptr, adapters, &size) != NO_ERROR)
            return result;
    }
    for (auto *adapter = adapters; adapter; adapter = adapter->Next)
    {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;
        for (auto *unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next)
        {
            auto *ipv4 = reinterpret_cast<sockaddr_in *>(unicast->Address.lpSockaddr);
            uint8_t prefix = unicast->OnLinkPrefixLength;
            if (prefix == 0 || prefix >= 31)
                continue;
            uint32_t mask = htonl(~0u << (32 - prefix));
            in_addr broadcast;
            broadcast.s_addr = ipv4->sin_addr.s_addr | ~mask;
            result.push_back(broadcast);
        }
    }
    return result;
}

std::string addressText(const in_addr &address)
{
    char text[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &address, text, sizeof text);
    return text;
}

// Reads up to and including '\n'. Returns false on timeout or a closed connection.
bool receiveLine(SOCKET socketId, std::string &line)
{
    line.clear();
    char character;
    while (recv(socketId, &character, 1, 0) == 1)
    {
        if (character == '\n')
            return true;
        line += character;
    }
    return false;
}

void setReceiveTimeout(SOCKET socketId, DWORD millis)
{
    setsockopt(socketId, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&millis), sizeof millis);
}

std::filesystem::path pairingFile()
{
    const char *appData = std::getenv("APPDATA");
    return std::filesystem::path(appData ? appData : ".") / "duality" / "paired-dsi.txt";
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
    if (!startWinsock())
    {
        error = "Winsock didn't start";
        return found;
    }
    SocketHandle udp(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
    if (udp.id == INVALID_SOCKET)
    {
        error = lastSocketError("socket");
        return found;
    }
    BOOL yes = TRUE;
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
    ULONGLONG deadline = GetTickCount64() + ULONGLONG(waitMillis);
    for (;;)
    {
        ULONGLONG now = GetTickCount64();
        if (now >= deadline)
            break;
        setReceiveTimeout(udp.id, DWORD(deadline - now));
        char buffer[128];
        sockaddr_in from = {};
        int fromLength = sizeof from;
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
    if (!startWinsock())
        return "Winsock didn't start";
    if (rom.empty() || rom.size() > MAX_ROM_BYTES)
        return "the ROM is empty or larger than 32 MB";

    SocketHandle tcp(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (tcp.id == INVALID_SOCKET)
        return lastSocketError("socket");
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(LINK_TCP_PORT);
    if (inet_pton(AF_INET, address.c_str(), &to.sin_addr) != 1)
        return "not an IPv4 address: " + address;
    if (connect(tcp.id, reinterpret_cast<sockaddr *>(&to), sizeof to) != 0)
        return lastSocketError("connect");

    RomHeader header;
    header.magic = ROM_MAGIC;
    header.version = LINK_VERSION;
    header.pairingCode = pairingCode;
    header.size = uint32_t(rom.size());
    header.crc32 = core::crc32(rom.data(), header.size);
    if (send(tcp.id, reinterpret_cast<const char *>(&header), sizeof header, 0) != sizeof header)
        return lastSocketError("send");

    std::string line;
    setReceiveTimeout(tcp.id, 10000);
    if (!receiveLine(tcp.id, line))
        return "the DSi didn't answer the header";
    if (line != "go")
        return line.rfind("error ", 0) == 0 ? line.substr(6) : "unexpected answer: " + line;

    constexpr uint32_t CHUNK = 16 * 1024;
    for (uint32_t sent = 0; sent < header.size;)
    {
        int length = int(std::min(CHUNK, header.size - sent));
        int put = send(tcp.id, reinterpret_cast<const char *>(rom.data() + sent), length, 0);
        if (put <= 0)
            return lastSocketError("send");
        sent += uint32_t(put);
        if (progress)
            progress(sent, header.size);
    }

    // The DSi reads the file back from its SD card before answering: allow for a slow card.
    setReceiveTimeout(tcp.id, 60000);
    if (!receiveLine(tcp.id, line))
        return "the DSi didn't confirm the build";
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

} // namespace remote

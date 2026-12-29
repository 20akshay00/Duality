// See pc_socket.h.

#include "dsi_link/send/pc_socket.h"

#ifdef _WIN32
#include <iphlpapi.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <cstdint>

namespace dsi_link {

namespace {

int lastErrorCode()
{
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

void setBlocking(SocketId socketId, bool blocking)
{
#ifdef _WIN32
    u_long nonBlocking = blocking ? 0 : 1;
    ioctlsocket(socketId, FIONBIO, &nonBlocking);
#else
    int flags = fcntl(socketId, F_GETFL, 0);
    fcntl(socketId, F_SETFL, blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
#endif
}

bool connectPending()
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EINPROGRESS;
#endif
}

// The broadcast address of `address` on a network with `mask` (both in network order), or none
// for a point-to-point link (a /31 or /32 has no broadcast).
bool broadcastOf(uint32_t address, uint32_t mask, in_addr &broadcast)
{
    const uint32_t hostBits = ~ntohl(mask);
    if (hostBits < 3 || ntohl(mask) == 0)
        return false;
    broadcast.s_addr = address | ~mask;
    return true;
}

} // namespace

bool startSockets()
{
#ifdef _WIN32
    static bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
#else
    return true;
#endif
}

SocketId openSocket(int type, int protocol)
{
    SocketId id = socket(AF_INET, type, protocol);
#ifdef SO_NOSIGPIPE // macOS: per socket (Linux uses MSG_NOSIGNAL in sendBytes)
    if (id != NO_SOCKET)
    {
        int yes = 1;
        setsockopt(id, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
    }
#endif
    return id;
}

void closeSocket(SocketId socketId)
{
#ifdef _WIN32
    closesocket(socketId);
#else
    close(socketId);
#endif
}

std::string lastSocketError(const char *what)
{
    return std::string(what) + " failed (socket error " + std::to_string(lastErrorCode()) + ")";
}

bool receiveTimedOut()
{
#ifdef _WIN32
    return WSAGetLastError() == WSAETIMEDOUT;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

int sendBytes(SocketId socketId, const void *bytes, int length)
{
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    return int(send(socketId, static_cast<const char *>(bytes), length, flags));
}

bool receiveLine(SocketId socketId, std::string &line)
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

void setReceiveTimeout(SocketId socketId, unsigned long millis)
{
#ifdef _WIN32
    DWORD value = millis;
#else
    timeval value = {time_t(millis / 1000), suseconds_t(millis % 1000 * 1000)};
#endif
    setsockopt(socketId, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&value), sizeof value);
}

std::string connectWithTimeout(SocketId socketId, const std::string &address, unsigned short port,
                               unsigned long millis)
{
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &to.sin_addr) != 1)
        return "not an IPv4 address: " + address;

    // Non-blocking while connecting, so select() can give up in time.
    setBlocking(socketId, false);
    std::string problem;
    if (connect(socketId, reinterpret_cast<sockaddr *>(&to), sizeof to) != 0 && !connectPending())
        problem = lastSocketError("connect");
    else
    {
        fd_set writable, failed;
        FD_ZERO(&writable);
        FD_ZERO(&failed);
        FD_SET(socketId, &writable);
        FD_SET(socketId, &failed);
        timeval wait = {decltype(timeval::tv_sec)(millis / 1000), decltype(timeval::tv_usec)(millis % 1000 * 1000)};
        // The first argument is ignored by Winsock; BSD sockets want the highest descriptor + 1.
        int ready = select(int(socketId) + 1, nullptr, &writable, &failed, &wait);
        // A refused connect shows in `failed` on Windows, but as writable with SO_ERROR set on
        // Linux and macOS: check both.
        int socketError = 0;
        socklen_t length = sizeof socketError;
        if (ready > 0)
            getsockopt(socketId, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&socketError), &length);
        if (ready == 0)
            problem = "connect timed out";
        else if (ready < 0 || FD_ISSET(socketId, &failed) || socketError != 0)
            problem = "connect refused";
    }
    setBlocking(socketId, true);
    return problem;
}

std::vector<in_addr> broadcastAddresses()
{
    std::vector<in_addr> result;
#ifdef _WIN32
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
            if (prefix == 0 || prefix > 32)
                continue;
            in_addr broadcast;
            if (broadcastOf(ipv4->sin_addr.s_addr, htonl(uint32_t(~0ull << (32 - prefix))), broadcast))
                result.push_back(broadcast);
        }
    }
#else
    ifaddrs *interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0)
        return result;
    for (ifaddrs *each = interfaces; each; each = each->ifa_next)
    {
        if (!each->ifa_addr || !each->ifa_netmask || each->ifa_addr->sa_family != AF_INET ||
            !(each->ifa_flags & IFF_UP) || (each->ifa_flags & IFF_LOOPBACK))
            continue;
        const auto *address = reinterpret_cast<const sockaddr_in *>(each->ifa_addr);
        const auto *mask = reinterpret_cast<const sockaddr_in *>(each->ifa_netmask);
        in_addr broadcast;
        if (broadcastOf(address->sin_addr.s_addr, mask->sin_addr.s_addr, broadcast))
            result.push_back(broadcast);
    }
    freeifaddrs(interfaces);
#endif
    return result;
}

} // namespace dsi_link

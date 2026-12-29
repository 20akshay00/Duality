// Socket helpers for the PC side of the link (dsi_link/send/sender.cpp, dsi_link/send/dsi_watcher.cpp).
// The one place that knows Winsock (Windows) from BSD sockets (Linux, macOS): callers use the
// names below and the calls both have (socket, recv, recvfrom, setsockopt).

#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#endif

#include <string>
#include <vector>

namespace dsi_link {

#ifdef _WIN32
using SocketId = SOCKET;
inline constexpr SocketId NO_SOCKET = INVALID_SOCKET;
#else
using SocketId = int;
inline constexpr SocketId NO_SOCKET = -1;
#endif

// Once per program before any socket call (Winsock's start; nothing to do elsewhere).
bool startSockets();

// A socket that never raises SIGPIPE (Linux and macOS end the program by default when a send
// goes to a connection the DSi closed). NO_SOCKET on failure.
SocketId openSocket(int type, int protocol);

void closeSocket(SocketId socketId);

// Closes a socket when it goes out of scope.
struct SocketHandle
{
    SocketId id = NO_SOCKET;
    explicit SocketHandle(SocketId socketId) : id(socketId) {}
    ~SocketHandle()
    {
        if (id != NO_SOCKET)
            closeSocket(id);
    }
    SocketHandle(const SocketHandle &) = delete;
    SocketHandle &operator=(const SocketHandle &) = delete;
};

// "<what> failed (socket error N)".
std::string lastSocketError(const char *what);

// After a failed recv: true when it was setReceiveTimeout's time running out.
bool receiveTimedOut();

// send() without SIGPIPE; the bytes put, or -1.
int sendBytes(SocketId socketId, const void *bytes, int length);

// Reads up to and including '\n' (not kept). False on timeout or a closed connection.
bool receiveLine(SocketId socketId, std::string &line);

void setReceiveTimeout(SocketId socketId, unsigned long millis);

// Connects `socketId` to address:port, giving up after `millis` (a plain connect to an address
// nobody answers waits about 21 s). Leaves the socket blocking. "" on success, else why not.
std::string connectWithTimeout(SocketId socketId, const std::string &address, unsigned short port,
                               unsigned long millis);

// The broadcast address of each IPv4 network the PC is on and that is up (address | ~mask),
// e.g. the Windows Mobile Hotspot's 192.168.137.255. One limited broadcast (255.255.255.255)
// would leave by one adapter only, which may not be the hotspot's.
std::vector<in_addr> broadcastAddresses();

} // namespace dsi_link

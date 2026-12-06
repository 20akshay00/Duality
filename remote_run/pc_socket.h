// Winsock helpers for the PC side of the link (remote_run/sender.cpp, remote_run/dsi_watcher.cpp).

#pragma once

#ifndef _WIN32
#error "The PC side of the link uses Winsock; other systems aren't supported yet."
#endif

#include <winsock2.h>
#include <ws2tcpip.h>

#include <string>

namespace remote {

// Winsock must be started once per program before any socket call.
bool startWinsock();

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

// "<what> failed (Winsock error N)".
std::string lastSocketError(const char *what);

// Reads up to and including '\n' (not kept). False on timeout or a closed connection.
bool receiveLine(SOCKET socketId, std::string &line);

void setReceiveTimeout(SOCKET socketId, unsigned long millis);

// Connects `socketId` to address:port, giving up after `millis` (a plain connect to an address
// nobody answers waits about 21 s). Leaves the socket blocking. "" on success, else why not.
std::string connectWithTimeout(SOCKET socketId, const std::string &address, unsigned short port,
                               unsigned long millis);

} // namespace remote

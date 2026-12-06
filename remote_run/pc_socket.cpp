// See pc_socket.h.

#include "remote_run/pc_socket.h"

namespace remote {

bool startWinsock()
{
    static bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
}

std::string lastSocketError(const char *what)
{
    return std::string(what) + " failed (Winsock error " + std::to_string(WSAGetLastError()) + ")";
}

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

void setReceiveTimeout(SOCKET socketId, unsigned long millis)
{
    DWORD value = millis;
    setsockopt(socketId, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&value), sizeof value);
}

std::string connectWithTimeout(SOCKET socketId, const std::string &address, unsigned short port,
                               unsigned long millis)
{
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    if (inet_pton(AF_INET, address.c_str(), &to.sin_addr) != 1)
        return "not an IPv4 address: " + address;

    // Non-blocking while connecting, so select() can give up in time.
    u_long nonBlocking = 1;
    ioctlsocket(socketId, FIONBIO, &nonBlocking);
    std::string problem;
    if (connect(socketId, reinterpret_cast<sockaddr *>(&to), sizeof to) != 0 &&
        WSAGetLastError() != WSAEWOULDBLOCK)
        problem = lastSocketError("connect");
    else
    {
        fd_set writable, failed;
        FD_ZERO(&writable);
        FD_ZERO(&failed);
        FD_SET(socketId, &writable);
        FD_SET(socketId, &failed);
        timeval wait = {long(millis / 1000), long(millis % 1000) * 1000};
        int ready = select(0, nullptr, &writable, &failed, &wait);
        if (ready == 0)
            problem = "connect timed out";
        else if (ready < 0 || FD_ISSET(socketId, &failed))
            problem = "connect refused";
    }
    nonBlocking = 0;
    ioctlsocket(socketId, FIONBIO, &nonBlocking);
    return problem;
}

} // namespace remote

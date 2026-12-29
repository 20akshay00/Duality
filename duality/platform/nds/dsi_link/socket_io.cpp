// See socket_io.h.

#if defined(DL_LINK)

#include "duality/platform/nds/dsi_link/socket_io.h"

#include <nds.h>
#include <sys/socket.h>
#include <cerrno>
#include <cstring>
#include <ctime>

namespace dsi_link {

void setNonBlocking(int socketId)
{
    unsigned long on = 1;
    ioctl(socketId, FIONBIO, &on);
}

bool receiveExactly(int socketId, void *destination, u32 size, int timeoutSeconds)
{
    u8 *bytes = static_cast<u8 *>(destination);
    u32 have = 0;
    time_t deadline = time(nullptr) + timeoutSeconds;
    while (have < size)
    {
        int got = recv(socketId, bytes + have, size - have, 0);
        if (got > 0)
        {
            have += u32(got);
            deadline = time(nullptr) + timeoutSeconds;
            continue;
        }
        if (got == 0 || (errno != EWOULDBLOCK && errno != EAGAIN))
            return false; // closed by the PC, or a network error
        if (time(nullptr) > deadline)
            return false;
        cothread_yield();
    }
    return true;
}

bool sendAll(int socketId, const void *bytes, u32 size, int timeoutSeconds)
{
    const u8 *from = static_cast<const u8 *>(bytes);
    u32 sent = 0;
    time_t deadline = time(nullptr) + timeoutSeconds;
    while (sent < size)
    {
        int put = send(socketId, from + sent, size - sent, 0);
        if (put > 0)
        {
            sent += u32(put);
            continue;
        }
        if (put < 0 && errno != EWOULDBLOCK && errno != EAGAIN)
            return false;
        if (time(nullptr) > deadline)
            return false;
        cothread_yield();
    }
    return true;
}

bool sendText(int socketId, const char *text)
{
    return sendAll(socketId, text, u32(strlen(text)), 2);
}

} // namespace dsi_link

#endif // DL_LINK

// See watch_queue.h.

#if defined(DL_LINK)

#include "duality/platform/nds/dsi_link/watch_queue.h"

#include <sys/socket.h>
#include <cerrno>
#include <cstdio>
#include <cstring>

namespace dsi_link {

bool WatchQueue::push(WatchKind kind, const void *payload, u32 bytes)
{
    if (bytes > MAX_MESSAGE_BYTES)
        bytes = MAX_MESSAGE_BYTES;
    // Room for this message and, if lines were lost before, the Dropped message ahead of it.
    constexpr u32 DROPPED_ROOM = sizeof(MessageHeader) + 16;
    const u32 need = sizeof(MessageHeader) + bytes + (dropped_ ? DROPPED_ROOM : 0);
    if (used_ + need > CAPACITY)
    {
        dropped_++;
        return false;
    }
    if (dropped_)
    {
        char text[16];
        int length = snprintf(text, sizeof text, "%lu", static_cast<unsigned long>(dropped_));
        used_ += encodeMessage(WatchKind::Dropped, text, u32(length), bytes_ + used_);
        dropped_ = 0;
    }
    used_ += encodeMessage(kind, payload, bytes, bytes_ + used_);
    return true;
}

bool WatchQueue::flush(int socketId)
{
    if (used_ == 0)
        return true;
    int put = send(socketId, bytes_, used_, 0);
    if (put < 0)
        return errno == EWOULDBLOCK || errno == EAGAIN;
    // TCP took the first `put` bytes, perhaps part of a message: the rest follows next time.
    // Keep count of how much of the message now at the front has gone already.
    u32 offset = 0;
    while (offset < u32(put))
    {
        if (headRemaining_ == 0)
        {
            MessageHeader header;
            memcpy(&header, bytes_ + offset, sizeof header);
            headRemaining_ = sizeof header + header.bytes;
        }
        u32 take = u32(put) - offset < headRemaining_ ? u32(put) - offset : headRemaining_;
        headRemaining_ -= take;
        offset += take;
    }
    memmove(bytes_, bytes_ + put, used_ - u32(put));
    used_ -= u32(put);
    return true;
}

void WatchQueue::startNewWatcher()
{
    if (headRemaining_ == 0)
        return;
    // The old watcher got the start of this message: the new one must start at a whole message.
    memmove(bytes_, bytes_ + headRemaining_, used_ - headRemaining_);
    used_ -= headRemaining_;
    headRemaining_ = 0;
}

} // namespace dsi_link

#endif // DL_LINK

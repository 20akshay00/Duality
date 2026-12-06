// WatchQueue: the messages waiting for the PC that watches this DSi (remote_run/protocol.h, "Watch").
// Built with DL_LINK only.
//
// Messages are queued as they happen (a debug::log line can come at any point of a frame) and sent
// once a frame, as much as the socket takes without waiting. With no PC watching, they stay
// queued, so the PC that connects later still sees how the program started. When the queue is
// full, new lines are lost and counted; a Dropped message says how many once there is room again.

#pragma once

#include "remote_run/protocol.h"

#include <nds/ndstypes.h>

namespace remote {

class WatchQueue
{
public:
    static constexpr u32 CAPACITY = 8 * 1024;

    // False when it didn't fit (and is counted as dropped).
    bool push(WatchKind kind, const void *payload, u32 bytes);

    // Sends as much as `socketId` takes now. False on a network error (the watcher is gone).
    bool flush(int socketId);

    // Before sending to a different watcher: drops what's left of a message the last one got
    // only part of, so the new watcher's stream starts at a message.
    void startNewWatcher();

    bool empty() const { return used_ == 0; }

private:
    u8 bytes_[CAPACITY];
    u32 used_ = 0;          // bytes queued, from the start of bytes_
    u32 headRemaining_ = 0; // bytes of the front message still unsent, when part of it went
    u32 dropped_ = 0; // messages lost since the last Dropped message
};

} // namespace remote

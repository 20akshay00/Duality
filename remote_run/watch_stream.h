// WatchStream: cuts the bytes a watched DSi sends (remote_run/protocol.h, "Watch messages") into
// messages. TCP delivers a byte stream, not packets: one read may hold half a message or
// several, so bytes are kept until a whole message has arrived. Plain C++ (tested in tests/remote_run).

#pragma once

#include "remote_run/protocol.h"

#include <cstdint>
#include <string>
#include <vector>

namespace remote {

struct WatchMessage
{
    WatchKind kind = WatchKind::Alive;
    std::string text;         // Program, Log, Dropped; Panic's message
    std::string panicFile;    // Panic only
    int panicLine = 0;        // Panic only
    FramesReport frames = {}; // Frames only
};

// The message as one line for a terminal or the editor's Output ("" for Alive and Replaced):
//   Program  "showcase started"            Panic    "PANIC at source/a.h:12: no sprite"
//   Log      the line itself                Dropped  "(3 log lines lost: the DSi's queue was full)"
//   Frames   "60 frames, 0 dropped; CPU 9.0 ms a frame, slowest 17.0 ms; link 0.3 ms; 3D 300 polygons, 120 vertices"
std::string describeWatchMessage(const WatchMessage &message);

class WatchStream
{
public:
    // Takes in received bytes; the whole messages among them are appended to `out`.
    // Returns false when the stream is broken (an unknown kind, a payload too large, a Frames
    // of the wrong size): the connection should be closed.
    bool feed(const uint8_t *bytes, size_t count, std::vector<WatchMessage> &out);

private:
    std::vector<uint8_t> pending_; // the start of a message whose rest hasn't arrived
};

} // namespace remote

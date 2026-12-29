// See watch_stream.h.

#include "dsi_link/send/watch_stream.h"

#include <cstdio>
#include <cstdlib>

namespace dsi_link {

namespace {

// "file\nline\nmessage" into its three parts; a missing part stays empty.
void splitPanic(const std::string &payload, WatchMessage &message)
{
    size_t first = payload.find('\n');
    if (first == std::string::npos)
    {
        message.text = payload;
        return;
    }
    message.panicFile = payload.substr(0, first);
    size_t second = payload.find('\n', first + 1);
    std::string line = payload.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    message.panicLine = std::atoi(line.c_str());
    if (second != std::string::npos)
        message.text = payload.substr(second + 1);
}

std::string millis(uint32_t micros)
{
    char text[16];
    std::snprintf(text, sizeof text, "%u.%u ms", unsigned(micros / 1000), unsigned(micros % 1000 / 100));
    return text;
}

} // namespace

std::string describeWatchMessage(const WatchMessage &message)
{
    switch (message.kind)
    {
    case WatchKind::Program:
        return message.text + " started";
    case WatchKind::Log:
        return message.text;
    case WatchKind::Panic:
        return "PANIC at " + message.panicFile + ":" + std::to_string(message.panicLine) + ": " + message.text;
    case WatchKind::Dropped:
        return "(" + message.text + " log lines lost: the DSi's queue was full)";
    case WatchKind::Frames:
    {
        const FramesReport &f = message.frames;
        std::string line = std::to_string(f.frames) + " frames, " + std::to_string(f.dropped) +
                           " dropped; CPU " + millis(f.meanMicros) + " a frame, slowest " +
                           millis(f.slowestMicros) + "; link " + millis(f.linkMicros);
        if (f.polygons != 0 || f.vertices != 0)
            line += "; 3D " + std::to_string(f.polygons) + " polygons, " + std::to_string(f.vertices) + " vertices";
        return line;
    }
    default:
        return "";
    }
}

bool WatchStream::feed(const uint8_t *bytes, size_t count, std::vector<WatchMessage> &out)
{
    pending_.insert(pending_.end(), bytes, bytes + count);
    size_t used = 0;
    while (pending_.size() - used >= sizeof(MessageHeader))
    {
        MessageHeader header;
        std::memcpy(&header, pending_.data() + used, sizeof header);
        if (header.kind > uint8_t(WatchKind::Replaced) || header.bytes > MAX_MESSAGE_BYTES)
            return false;
        if (pending_.size() - used < sizeof header + header.bytes)
            break; // the rest of this message is still on its way
        const uint8_t *payload = pending_.data() + used + sizeof header;
        WatchMessage message;
        message.kind = WatchKind(header.kind);
        std::string text(reinterpret_cast<const char *>(payload), header.bytes);
        switch (message.kind)
        {
        case WatchKind::Frames:
            if (header.bytes != sizeof(FramesReport))
                return false;
            std::memcpy(&message.frames, payload, sizeof(FramesReport));
            break;
        case WatchKind::Panic:
            splitPanic(text, message);
            break;
        default:
            message.text = text;
            break;
        }
        out.push_back(message);
        used += sizeof header + header.bytes;
    }
    pending_.erase(pending_.begin(), pending_.begin() + long(used));
    return true;
}

} // namespace dsi_link

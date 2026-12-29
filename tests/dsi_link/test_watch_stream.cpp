// WatchStream (dsi_link/send/watch_stream.h): messages from a watched DSi, cut out of a TCP byte stream
// that may split them anywhere or join several in one read.

#include "dsi_link/send/watch_stream.h"
#include "tests/check.h"

#include <cstring>
#include <string>

namespace {

std::vector<uint8_t> encoded(dsi_link::WatchKind kind, const std::string &text)
{
    std::vector<uint8_t> out(sizeof(dsi_link::MessageHeader) + text.size());
    out.resize(dsi_link::encodeMessage(kind, text.data(), uint32_t(text.size()), out.data()));
    return out;
}

} // namespace

TEST(watch_stream_reassembles_messages_split_across_reads)
{
    std::vector<uint8_t> bytes = encoded(dsi_link::WatchKind::Log, "hello");
    std::vector<uint8_t> second = encoded(dsi_link::WatchKind::Program, "showcase");
    bytes.insert(bytes.end(), second.begin(), second.end());

    dsi_link::WatchStream stream;
    std::vector<dsi_link::WatchMessage> out;
    // One byte at a time: nothing comes out until a message is whole.
    for (size_t i = 0; i < bytes.size(); i++)
    {
        CHECK(stream.feed(&bytes[i], 1, out));
        if (i < 8)
            CHECK(out.empty());
    }
    CHECK(out.size() == 2);
    CHECK(out[0].kind == dsi_link::WatchKind::Log && out[0].text == "hello");
    CHECK(out[1].kind == dsi_link::WatchKind::Program && out[1].text == "showcase");
}

TEST(watch_stream_reads_panics_frames_and_empty_messages)
{
    std::vector<uint8_t> bytes = encoded(dsi_link::WatchKind::Panic, "source/player.h\n42\nno sprite");
    dsi_link::FramesReport report = {60, 2, 9000, 17000, 300, 120, 480};
    std::vector<uint8_t> frames(sizeof(dsi_link::MessageHeader) + sizeof report);
    dsi_link::encodeMessage(dsi_link::WatchKind::Frames, &report, sizeof report, frames.data());
    bytes.insert(bytes.end(), frames.begin(), frames.end());
    std::vector<uint8_t> alive = encoded(dsi_link::WatchKind::Alive, "");
    bytes.insert(bytes.end(), alive.begin(), alive.end());

    dsi_link::WatchStream stream;
    std::vector<dsi_link::WatchMessage> out;
    CHECK(stream.feed(bytes.data(), bytes.size(), out)); // all three in one read
    CHECK(out.size() == 3);
    CHECK(out[0].panicFile == "source/player.h" && out[0].panicLine == 42 && out[0].text == "no sprite");
    CHECK(out[1].kind == dsi_link::WatchKind::Frames);
    CHECK(out[1].frames.frames == 60 && out[1].frames.slowestMicros == 17000 && out[1].frames.vertices == 480);
    CHECK(out[2].kind == dsi_link::WatchKind::Alive && out[2].text.empty());
}

TEST(watch_messages_read_as_one_line_each)
{
    dsi_link::WatchMessage panic;
    panic.kind = dsi_link::WatchKind::Panic;
    panic.panicFile = "source/player.h";
    panic.panicLine = 42;
    panic.text = "no sprite";
    CHECK(dsi_link::describeWatchMessage(panic) == "PANIC at source/player.h:42: no sprite");

    dsi_link::WatchMessage frames;
    frames.kind = dsi_link::WatchKind::Frames;
    frames.frames = {60, 1, 9050, 17000, 300, 0, 0};
    CHECK(dsi_link::describeWatchMessage(frames) ==
          "60 frames, 1 dropped; CPU 9.0 ms a frame, slowest 17.0 ms; link 0.3 ms");

    dsi_link::WatchMessage alive;
    CHECK(dsi_link::describeWatchMessage(alive).empty());
}

TEST(watch_stream_refuses_a_broken_stream)
{
    dsi_link::WatchStream unknownKind;
    std::vector<dsi_link::WatchMessage> out;
    uint8_t badKind[4] = {99, 0, 0, 0};
    CHECK(!unknownKind.feed(badKind, sizeof badKind, out));

    dsi_link::WatchStream tooLong;
    uint8_t badSize[4] = {uint8_t(dsi_link::WatchKind::Log), 0, 0xFF, 0xFF};
    CHECK(!tooLong.feed(badSize, sizeof badSize, out));

    dsi_link::WatchStream shortFrames;
    std::vector<uint8_t> bytes = encoded(dsi_link::WatchKind::Frames, "abc");
    CHECK(!shortFrames.feed(bytes.data(), bytes.size(), out));
    CHECK(out.empty());
}

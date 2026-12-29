// FramesHistory (dsi_link/send/frames_history.h): the last minute of a DSi's Frames reports.

#include "dsi_link/send/frames_history.h"
#include "tests/check.h"

namespace {

dsi_link::FramesReport second(uint16_t frames)
{
    dsi_link::FramesReport r = {};
    r.frames = frames;
    return r;
}

} // namespace

TEST(frames_history_keeps_reports_oldest_first)
{
    dsi_link::FramesHistory history;
    CHECK(history.count() == 0);
    history.add(second(1));
    history.add(second(2));
    CHECK(history.count() == 2);
    CHECK(history.at(0).frames == 1);
    CHECK(history.at(1).frames == 2);
}

TEST(frames_history_drops_the_oldest_after_a_minute)
{
    dsi_link::FramesHistory history;
    for (int i = 0; i < dsi_link::FramesHistory::SECONDS + 5; i++)
        history.add(second(uint16_t(i)));
    CHECK(history.count() == dsi_link::FramesHistory::SECONDS);
    CHECK(history.at(0).frames == 5);
    CHECK(history.at(dsi_link::FramesHistory::SECONDS - 1).frames == dsi_link::FramesHistory::SECONDS + 4);
    history.clear();
    CHECK(history.count() == 0);
}

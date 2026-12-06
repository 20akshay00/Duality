// FramesHistory (remote_run/frames_history.h): the last minute of a DSi's Frames reports.

#include "remote_run/frames_history.h"
#include "tests/check.h"

namespace {

remote::FramesReport second(uint16_t frames)
{
    remote::FramesReport r = {};
    r.frames = frames;
    return r;
}

} // namespace

TEST(frames_history_keeps_reports_oldest_first)
{
    remote::FramesHistory history;
    CHECK(history.count() == 0);
    history.add(second(1));
    history.add(second(2));
    CHECK(history.count() == 2);
    CHECK(history.at(0).frames == 1);
    CHECK(history.at(1).frames == 2);
}

TEST(frames_history_drops_the_oldest_after_a_minute)
{
    remote::FramesHistory history;
    for (int i = 0; i < remote::FramesHistory::SECONDS + 5; i++)
        history.add(second(uint16_t(i)));
    CHECK(history.count() == remote::FramesHistory::SECONDS);
    CHECK(history.at(0).frames == 5);
    CHECK(history.at(remote::FramesHistory::SECONDS - 1).frames == remote::FramesHistory::SECONDS + 4);
    history.clear();
    CHECK(history.count() == 0);
}

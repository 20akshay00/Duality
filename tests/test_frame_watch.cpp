// FrameWatch (duality/frame_watch.h): dropped frames counted from the VBlanks between
// presents, a log line only for seconds with drops, naming the slowest frame's stages.

#include "duality/frame_watch.h"
#include "tests/check.h"

#include <cstring>
#include <string>

namespace {

// A frame whose stages took these ticks (the test platform's ticksToMicros is the identity).
FrameTimes timesOf(uint32_t render, uint32_t process = 100, uint32_t audio = 50)
{
    FrameTimes t;
    t.ticks[int(FrameStage::Render)] = render;
    t.ticks[int(FrameStage::Process)] = process;
    t.ticks[int(FrameStage::Audio)] = audio;
    return t;
}

} // namespace

TEST(frame_watch_counts_dropped_frames_and_reports_once_a_second)
{
    FrameWatch w;
    RenderStats render;
    uint32_t vblanks = 1000;
    CHECK(!w.frame(vblanks, timesOf(5000), render)); // the first frame only starts the count
    int seconds = 0;
    for (int i = 1; i <= 59; i++) // a second of frames on time
        seconds += w.frame(++vblanks, timesOf(5000), render);
    CHECK(seconds == 0 && w.dropped() == 0);
    CHECK(w.frame(++vblanks, timesOf(5000), render)); // 60 VBlanks: the second ends
    CHECK(w.lastSecond().frames == 60 && w.lastSecond().dropped == 0);
    CHECK(w.lastSecond().stageMicros[int(FrameStage::Render)] == 5000);
    char line[200];
    CHECK(w.describe(line, sizeof line) == 0); // nothing dropped: nothing to say

    // A second with two slow frames, each taking two VBlanks.
    render.lineMicros = 9900;
    for (int i = 0; i < 2; i++)
    {
        vblanks += 2;
        w.frame(vblanks, timesOf(11300, 200, 250), render);
    }
    render.lineMicros = 0;
    bool ended = false;
    while (!ended)
        ended = w.frame(++vblanks, timesOf(5000), render);
    CHECK(w.dropped() == 2 && w.lastSecond().dropped == 2 && w.lastSecond().frames == 58);
    CHECK(w.lastSecond().slowestMicros == 11750 && w.lastSecond().slowestLineMicros == 9900);
    CHECK(w.describe(line, sizeof line) > 0);
    CHECK(std::string(line) ==
          "frames dropped: 2 in the last second; slowest frame 11.7 ms: render 11.3 (lines 9.9), audio 0.2, process 0.2");
}

// A replay's report (input_replay.h): the worst second kept, a summary line for any second.
TEST(frame_watch_keeps_the_worst_second_and_summarizes_any)
{
    FrameWatch w;
    RenderStats render;
    uint32_t vblanks = 1000;
    w.frame(vblanks, timesOf(5000), render);
    auto second = [&](uint32_t renderTicks, int slowFrames) {
        for (int i = 0; i < slowFrames; i++)
        {
            vblanks += 2;
            w.frame(vblanks, timesOf(renderTicks), render);
        }
        while (!w.frame(++vblanks, timesOf(renderTicks), render))
        {
        }
    };
    second(5000, 0);
    CHECK(w.worstSecond().slowestMicros == 5150);
    second(6000, 0); // slower, no drops: the new worst
    CHECK(w.worstSecond().slowestMicros == 6150);
    second(5000, 1); // a drop beats a slower frame
    CHECK(w.worstSecond().dropped == 1);
    second(9000, 0); // much slower but no drop: still the second with the drop
    CHECK(w.worstSecond().dropped == 1 && w.lastSecond().slowestMicros == 9150);

    char line[200];
    CHECK(FrameWatch::summarize(w.lastSecond(), line, sizeof line) > 0);
    CHECK(std::string(line) ==
          "dropped 0, frame mean 9.1 ms, 3d send max 0.0 ms, slowest 9.1 ms: render 9.0, process 0.1");
}

// A scene change's hitch: the slowest single frame of the run, kept whichever second it fell in, even
// when a later second has more drops.
TEST(frame_watch_keeps_the_slowest_frame_of_the_run)
{
    FrameWatch w;
    RenderStats render;
    uint32_t vblanks = 1000;
    w.frame(vblanks, timesOf(90000), render); // the first frame only starts the count: never the worst
    CHECK(w.worstFrame().micros == 0);
    for (int i = 0; i < 10; i++)
        w.frame(++vblanks, timesOf(5000), render);
    FrameTimes hitch = timesOf(2000);
    hitch.ticks[int(FrameStage::SceneChange)] = 38000;
    vblanks += 3;
    w.frame(vblanks, hitch, render); // frame 12
    for (int i = 0; i < 200; i++)   // later seconds, each with drops but no frame as slow
    {
        vblanks += 2;
        w.frame(vblanks, timesOf(20000), render);
    }
    const FrameWatch::Frame worst = w.worstFrame();
    CHECK(worst.number == 12 && worst.micros == 40150);
    CHECK(worst.stageMicros[int(FrameStage::SceneChange)] == 38000);
    char line[200];
    CHECK(FrameWatch::summarize(worst, line, sizeof line) > 0);
    CHECK(std::string(line) == "worst frame 40.1 ms (frame 12): scene change 38.0, render 2.0, process 0.1");
}

TEST(frame_watch_counts_idle_frames_as_shown_and_adds_their_time)
{
    FrameWatch w;
    RenderStats render;
    uint32_t vblanks = 1000;
    w.frame(vblanks, timesOf(850), render); // starts the count
    for (int i = 0; i < 50; i++)           // idle frames (idle_frames.h): 20 ticks each
        w.idleFrame(++vblanks, 20);
    bool ended = false;
    for (int i = 0; i < 10; i++) // frames that run: 1000 ticks each
        ended = w.frame(++vblanks, timesOf(850), render);
    CHECK(ended);
    CHECK(w.dropped() == 0); // the idle VBlanks are no drops
    CHECK(w.lastSecond().frames == 10 && w.lastSecond().idle == 50);
    CHECK(w.lastSecond().busyMicros == 50 * 20 + 10 * 1000);

    // A second stretched by idle frames (120 VBlanks) is scaled to 60.
    for (int i = 0; i < 119; i++)
        w.idleFrame(++vblanks, 10);
    CHECK(w.frame(++vblanks, timesOf(850), render));
    CHECK(w.lastSecond().busyMicros == (119 * 10 + 1000) / 2);
}

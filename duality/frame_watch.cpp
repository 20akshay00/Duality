#include "duality/frame_watch.h"

#include "duality/nodes/servers/renderer.h"
#include "duality/platform/platform.h"

#include <cstdio>

namespace {

// "11.3": microseconds as milliseconds with one decimal.
void millis(char *out, int size, uint32_t micros)
{
    std::snprintf(out, size_t(size), "%u.%u", unsigned(micros / 1000), unsigned(micros / 100 % 10));
}

// Appends a frame's three longest stages (" render 11.3 (lines 9.9), audio 0.2") at out[n]; lineMicros: its
// line tables, named after render when 0.1 ms or more.
int appendLongestStages(const uint32_t (&stageMicros)[FRAME_STAGE_COUNT], uint32_t lineMicros, char *out, int n,
                        int size)
{
    char ms[16];
    bool used[FRAME_STAGE_COUNT] = {};
    for (int k = 0; k < 3 && n < size; k++)
    {
        int best = -1;
        for (int i = 0; i < FRAME_STAGE_COUNT; i++)
            if (!used[i] && (best < 0 || stageMicros[i] > stageMicros[best]))
                best = i;
        if (best < 0 || stageMicros[best] < 100) // under 0.1 ms: not worth naming
            break;
        used[best] = true;
        millis(ms, sizeof ms, stageMicros[best]);
        n += std::snprintf(out + n, size_t(size - n), "%s %s %s", k ? "," : "", FRAME_STAGE_NAMES[best], ms);
        if (best == int(FrameStage::Render) && lineMicros >= 100 && n < size)
        {
            millis(ms, sizeof ms, lineMicros);
            n += std::snprintf(out + n, size_t(size - n), " (lines %s)", ms);
        }
    }
    return n;
}

} // namespace

bool FrameWatch::frame(uint32_t vblanks, const FrameTimes &times, const RenderStats &render, uint32_t geometrySendTicks)
{
    framesSoFar_++;
    if (!started_)
    {
        started_ = true;
        lastVBlanks_ = secondStart_ = vblanks;
        return false;
    }
    const uint32_t passed = vblanks - lastVBlanks_; // unsigned: wraps correctly
    lastVBlanks_ = vblanks;
    if (passed > 1)
    {
        droppedNow_ += int(passed - 1);
        dropped_ += passed - 1;
    }
    frames_++;
    uint32_t total = 0;
    for (int i = 0; i < FRAME_STAGE_COUNT; i++)
    {
        stageTicks_[i] += times.ticks[i];
        total += times.ticks[i];
    }
    imageMicros_ += uint32_t(render.imageMicros);
    spriteMicros_ += uint32_t(render.spriteMicros);
    textMicros_ += uint32_t(render.textMicros);
    lineMicros_ += uint32_t(render.lineMicros);
    geometrySendTicks_ += geometrySendTicks;
    if (geometrySendTicks > slowestGeometrySendTicks_)
        slowestGeometrySendTicks_ = geometrySendTicks;
    if (total > worstFrameTicks_)
    {
        worstFrameTicks_ = total;
        worstFrame_ = times;
        worstFrameNumber_ = framesSoFar_;
    }
    if (total >= slowestTicks_)
    {
        slowestTicks_ = total;
        slowest_ = times;
        slowestLineMicros_ = uint32_t(render.lineMicros);
    }
    if (vblanks - secondStart_ < uint32_t(SECOND))
        return false;

    // The second is over: averages, converted once.
    Second s;
    s.frames = frames_;
    s.dropped = droppedNow_;
    s.idle = idleNow_;
    {
        uint64_t busy = idleTicks_;
        for (uint64_t t : stageTicks_)
            busy += t;
        const uint32_t micros = platform::ticksToMicros(uint32_t(busy < 0xFFFFFFFFu ? busy : 0xFFFFFFFFu));
        s.busyMicros = uint32_t(uint64_t(micros) * SECOND / (vblanks - secondStart_));
    }
    const uint32_t n = uint32_t(frames_ > 0 ? frames_ : 1);
    for (int i = 0; i < FRAME_STAGE_COUNT; i++)
    {
        s.stageMicros[i] = platform::ticksToMicros(uint32_t(stageTicks_[i] / n));
        s.slowestStages[i] = platform::ticksToMicros(slowest_.ticks[i]);
        s.slowestMicros += s.slowestStages[i];
    }
    s.imageMicros = imageMicros_ / n;
    s.spriteMicros = spriteMicros_ / n;
    s.textMicros = textMicros_ / n;
    s.lineMicros = lineMicros_ / n;
    s.slowestLineMicros = slowestLineMicros_;
    s.geometrySendMicros = platform::ticksToMicros(uint32_t(geometrySendTicks_ / n));
    s.slowestGeometrySendMicros = platform::ticksToMicros(slowestGeometrySendTicks_);
    last_ = s;
    // The worst: the most drops, then the slowest frame.
    if (seconds_++ == 0 || s.dropped > worst_.dropped ||
        (s.dropped == worst_.dropped && s.slowestMicros > worst_.slowestMicros))
        worst_ = s;

    secondStart_ = vblanks;
    for (uint64_t &t : stageTicks_)
        t = 0;
    imageMicros_ = spriteMicros_ = textMicros_ = lineMicros_ = 0;
    slowestTicks_ = 0;
    slowest_ = {};
    slowestLineMicros_ = 0;
    geometrySendTicks_ = 0;
    slowestGeometrySendTicks_ = 0;
    frames_ = droppedNow_ = idleNow_ = 0;
    idleTicks_ = 0;
    return true;
}

int FrameWatch::describe(char *out, int size) const
{
    const Second &s = last_;
    if (s.dropped == 0 || size <= 0)
        return 0;
    char ms[16];
    millis(ms, sizeof ms, s.slowestMicros);
    int n = std::snprintf(out, size_t(size), "frames dropped: %d in the last second; slowest frame %s ms:", s.dropped, ms);
    n = appendLongestStages(s.slowestStages, s.slowestLineMicros, out, n, size);
    return n < size ? n : size - 1;
}

int FrameWatch::summarize(const Second &s, char *out, int size)
{
    if (size <= 0)
        return 0;
    uint32_t mean = 0;
    for (uint32_t stage : s.stageMicros)
        mean += stage;
    char meanMs[16], slowestMs[16], sendMs[16];
    millis(meanMs, sizeof meanMs, mean);
    millis(slowestMs, sizeof slowestMs, s.slowestMicros);
    millis(sendMs, sizeof sendMs, s.slowestGeometrySendMicros);
    int n = std::snprintf(out, size_t(size), "dropped %d, frame mean %s ms, 3d send max %s ms, slowest %s ms:",
                          s.dropped, meanMs, sendMs, slowestMs);
    if (n < size)
        n = appendLongestStages(s.slowestStages, s.slowestLineMicros, out, n, size);
    return n < size ? n : size - 1;
}

FrameWatch::Frame FrameWatch::worstFrame() const
{
    Frame f;
    f.number = worstFrameNumber_;
    for (int i = 0; i < FRAME_STAGE_COUNT; i++)
    {
        f.stageMicros[i] = platform::ticksToMicros(worstFrame_.ticks[i]);
        f.micros += f.stageMicros[i];
    }
    return f;
}

int FrameWatch::summarize(const Frame &f, char *out, int size)
{
    if (size <= 0)
        return 0;
    char ms[16];
    millis(ms, sizeof ms, f.micros);
    int n = std::snprintf(out, size_t(size), "worst frame %s ms (frame %u):", ms, unsigned(f.number));
    if (n < size)
        n = appendLongestStages(f.stageMicros, 0, out, n, size);
    return n < size ? n : size - 1;
}

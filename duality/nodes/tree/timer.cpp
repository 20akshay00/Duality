#include "duality/nodes/tree/timer.h"

#include "duality/nodes/tree/idle_frames.h"

DL_TYPE(Timer,
        DL_FIELD(waitTime),
        DL_FIELD(oneShot),
        DL_FIELD(autostart),
        DL_FIELD(paused),
        DL_SIGNAL(timeout),
        DL_METHOD(start),
        DL_METHOD(stop));

namespace {

constexpr int FRAMES_PER_SECOND = 60;
constexpr fx12 LONGEST = 3600; // seconds: waitTime * 60 stays inside fx12's range (about 524 000)

int framesFor(fx12 seconds)
{
    if (seconds > LONGEST)
        seconds = LONGEST;
    const int frames = (seconds * FRAMES_PER_SECOND).roundToInt();
    return frames < 1 ? 1 : frames;
}

} // namespace

void Timer::start()
{
    framesLeft_ = framesFor(waitTime);
    counted_.restart();
}

void Timer::stop()
{
    framesLeft_ = 0;
}

fx12 Timer::timeLeft() const
{
    return fx12(framesLeft_) / FRAMES_PER_SECOND;
}

void Timer::engineEnterTree()
{
    if (autostart && isStopped())
        start();
}

void Timer::engineProcess()
{
    const int frames = counted_.advance(!isStopped() && !paused); // more than 1 after idle frames
    if (frames == 0)
        return;
    framesLeft_ -= frames;
    if (framesLeft_ > 0)
    {
        idle_frames::requestFrameIn(framesLeft_); // the timeout's frame runs
        return;
    }
    framesLeft_ = 0;
    if (!oneShot)
    {
        framesLeft_ = framesFor(waitTime); // counting on: not start(), which counts this frame again
        idle_frames::requestFrameIn(framesLeft_);
    }
    timeout.emit(*this); // last: a handler may stop(), start() or free the timer
}

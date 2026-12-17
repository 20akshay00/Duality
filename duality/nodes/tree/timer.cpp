#include "duality/nodes/tree/timer.h"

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
    if (isStopped() || paused)
        return;
    if (--framesLeft_ > 0)
        return;
    if (!oneShot)
        start();
    timeout.emit(*this); // last: a handler may stop(), start() or free the timer
}

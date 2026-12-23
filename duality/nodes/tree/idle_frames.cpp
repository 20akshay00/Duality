#include "duality/nodes/tree/idle_frames.h"

namespace idle_frames {

namespace {

constexpr uint32_t NEVER = 0xFFFFFFFFu;

bool enabled_ = false;
bool followUp_ = false; // the next frame runs: the one after a frame that ran for a reason
uint32_t frame_ = 0;   // beginFrame() calls so far
uint32_t lastRun_ = 0; // frame_ of the last frame that ran
int step_ = 1;
uint32_t wakeAt_ = 1; // the soonest frame_ asked for since the last run frame began (the first frame runs)

} // namespace

void setEnabled(bool on) { enabled_ = on; }
bool enabled() { return enabled_; }
uint32_t frame() { return frame_; }
int step() { return step_; }

void requestFrameIn(int frames)
{
    const uint32_t at = frame_ + uint32_t(frames < 1 ? 1 : frames);
    if (at < wakeAt_)
        wakeAt_ = at;
}

void requestFrame() { requestFrameIn(1); }

int framesUntilWake()
{
    if (wakeAt_ == NEVER)
        return 0x7FFFFFFF;
    return wakeAt_ > frame_ ? int(wakeAt_ - frame_) : 0;
}

bool beginFrame(bool inputActive)
{
    frame_++;
    const bool asked = inputActive || frame_ >= wakeAt_;
    if (enabled_ && !asked && !followUp_)
        return false; // idle: the requests stand
    // A frame that ran for a reason gets one follow-up: a script may have changed a node after that
    // node's engineProcess (process() interleaves them; tweens and coroutines run after it), or added a
    // node, which starts next frame. The follow-up sees the change one frame later, with step() 1.
    followUp_ = asked || !enabled_;
    step_ = int(frame_ - lastRun_);
    lastRun_ = frame_;
    wakeAt_ = NEVER; // this frame's parts ask again
    return true;
}

void reset()
{
    enabled_ = false;
    followUp_ = false;
    frame_ = lastRun_ = 0;
    step_ = 1;
    wakeAt_ = 1;
}

} // namespace idle_frames

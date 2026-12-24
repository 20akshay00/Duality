#include "duality/nodes/tree/pausing.h"

#include "duality/core/assert.h"
#include "duality/core/input/input.h"
#include "duality/nodes/tree/idle_frames.h"

namespace pausing {

namespace {

constexpr uint32_t bit(ProcessMode mode) { return 1u << int(mode); }

bool paused_ = false; // as last asked; pausedNow_ follows at the next beginFrame()
int freezeLeft_ = 0;
int slowEvery_ = 1, slowCount_ = 0;

bool pausedNow_ = false;
bool pausablesRun_ = true;
uint32_t running_ = bit(ProcessMode::Pausable) | bit(ProcessMode::Always);

} // namespace

void setPaused(bool paused) { paused_ = paused; }
bool paused() { return paused_; }

void freezeFor(int frames)
{
    DL_ASSERT(frames >= 0, "freezeFor(%d): the frames can't be negative", frames);
    if (frames > freezeLeft_) // two hits at once: the longer one, not their sum
        freezeLeft_ = frames;
}

int frozenFrames() { return freezeLeft_; }

void setSlowMotion(int everyNthFrame)
{
    DL_ASSERT(everyNthFrame >= 1, "setSlowMotion(%d): 1 (normal speed) or more", everyNthFrame);
    if (everyNthFrame == slowEvery_)
        return; // set every frame by a script: the count goes on
    slowEvery_ = everyNthFrame;
    slowCount_ = 0;
}

int slowMotion() { return slowEvery_; }

void beginFrame()
{
    const bool pauseChanged = pausedNow_ != paused_, ranBefore = pausablesRun_;
    pausedNow_ = paused_;
    pausablesRun_ = !pausedNow_;
    if (!pausedNow_ && freezeLeft_ > 0) // a pause during a hit-stop keeps the rest of it for later
    {
        freezeLeft_--;
        pausablesRun_ = false;
    }
    else if (!pausedNow_ && slowEvery_ > 1)
    {
        pausablesRun_ = slowCount_ == 0;
        slowCount_ = (slowCount_ + 1) % slowEvery_;
    }
    running_ = bit(ProcessMode::Always) | (pausablesRun_ ? bit(ProcessMode::Pausable) : 0u) |
               (pausedNow_ ? bit(ProcessMode::WhenPaused) : 0u);

    // Idle frames: a held part can't ask for the frame it goes on in, so its frames are asked for here.
    // Every frame while held or slowed, so that a held part never sees step() above 1. A paused scene
    // asks for nothing.
    if (pauseChanged || (!pausedNow_ && (slowEvery_ > 1 || !pausablesRun_ || !ranBefore)))
        idle_frames::requestFrame();

    input::updateHeldOver(pausablesRun_ ? input::PausableNodes::Run
                          : pausedNow_  ? input::PausableNodes::Paused
                                        : input::PausableNodes::Held);
}

uint32_t runningModes() { return running_; }

bool runs(const Node &node) { return running_ & bit(node.effectiveProcessMode()); }
bool runsWithoutOwner() { return pausablesRun_; }

bool takesInput(const Node &node)
{
    const ProcessMode mode = node.effectiveProcessMode();
    return mode == ProcessMode::Pausable ? !pausedNow_ : (running_ & bit(mode)) != 0;
}

InputOf::InputOf(const Node *node)
    : heldOver_(input::hasHeldOver() && (!node || node->effectiveProcessMode() == ProcessMode::Pausable))
{
    if (heldOver_)
        input::useHeldOver(true);
}

InputOf::~InputOf()
{
    if (heldOver_)
        input::useHeldOver(false);
}

void reset()
{
    paused_ = pausedNow_ = false;
    freezeLeft_ = 0;
    slowEvery_ = 1;
    slowCount_ = 0;
    pausablesRun_ = true;
    running_ = bit(ProcessMode::Pausable) | bit(ProcessMode::Always);
    input::resetHeldOver();
}

} // namespace pausing

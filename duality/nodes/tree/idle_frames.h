// Idle frames (docs/console-plan.md, C1): with the mode on, a frame in which nothing asked to run is
// skipped. The loop still wakes at every VBlank, reads the buttons and asks beginFrame() whether to run
// the frame; an idle frame does no process(), physics or rendering, and the screens keep their picture.
//
// What keeps a frame awake is a request: any input, a part that changes every frame (a tween, a
// particle effect, a transition) calling requestFrame(), or a part that changes later (a Timer's
// timeout, an animation's next frame) calling requestFrameIn(n). Requests are made while a frame runs
// and hold for the frames after it; each run frame starts with none. A frame that ran for a reason gets
// one follow-up frame, which sees what scripts changed after a part's turn (beginFrame).
//
// Frame counts include idle frames: frame() goes up at every VBlank the loop sees, and step() says how
// many frames the running frame stands for (1, or 1 + the idle frames before it). Frame-counted parts
// advance by step(), so a Timer fires on the same frame with the mode on or off.

#pragma once

#include <cstdint>

namespace idle_frames {

// The game's switch (SceneTree::setLowProcessorMode). Off: every frame runs and step() is always 1.
void setEnabled(bool on);
bool enabled();

// Frames since the start, idle ones included.
uint32_t frame();
// How many frames the running frame stands for: 1, or more after idle frames. Advance frame counts by it.
int step();

// The next frame runs.
void requestFrame();
// The frame `frames` from now runs (1: the next). 0 or less is the next frame.
void requestFrameIn(int frames);
// The soonest requested frame, as frames from now (1: the next); a large number when none was asked.
int framesUntilWake();

// The loop, once per VBlank, after reading input: whether this frame runs. `inputActive`: a button held
// or changed, the stylus down or lifted, the lid moved, the microphone in use.
bool beginFrame(bool inputActive);

void reset(); // (tests) the mode off, the count from 0, no request

} // namespace idle_frames

// The frames a part that stops and starts (a Timer, an animation) counts in a run frame: step() while it
// was already counting at the last run frame, 1 when it starts now, 0 while it is stopped. A part whose
// own fields start or stop it (`playing`, `paused`) can't see the change happen; this sees it at the
// next run frame, which is exact because a change made after the part ran is seen in the follow-up
// frame, where step() is 1.
class CountedFrames
{
public:
    int advance(bool counting)
    {
        const int frames = !counting ? 0 : counting_ ? idle_frames::step() : 1;
        counting_ = counting;
        return frames;
    }
    // Starting over (Timer::start): this frame counts as the first.
    void restart() { counting_ = false; }

private:
    bool counting_ = false;
};

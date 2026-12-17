// GestureRecognizer: turns one Touch per frame into Gestures (gestures.h). Plain state, no nodes, so
// tests feed it touch sequences directly; core/input/input.cpp owns the one the game reads.
//
// A touch is "pressing" until it leaves the dead zone (then a drag) or outlasts the long-press time
// (then a long press, which can still become a drag). Lifting a short press is a tap. The dead zone is
// measured from where the touch began, so jitter around a still stylus never starts a drag; once a
// drag has started every pixel counts.

#pragma once

#include "duality/core/input/gestures.h"
#include "duality/core/input/input.h"

namespace input {

class GestureRecognizer
{
public:
    // The flick speed is measured over this many frames before the release.
    static constexpr int FLICK_FRAMES = 4;

    void setSettings(const GestureSettings &settings);
    const GestureSettings &settings() const { return settings_; }

    // One frame: the gestures this touch state makes.
    const Gestures &update(const Touch &touch);
    const Gestures &current() const { return now_; }

    // Forgets the touch in progress without reporting its end (input muted by a transition):
    // the stylus must come down again before anything is recognised.
    void cancel();

private:
    enum class Phase : uint8_t { Idle, Pressing, LongPressed, Dragging };

    GestureSettings settings_;
    int tapFrames_ = 15, doubleTapFrames_ = 18, longPressFrames_ = 30;

    Gestures now_;
    Phase phase_ = Phase::Idle;
    int heldFrames_ = 0;
    int lastX_ = 0, lastY_ = 0; // the previous drag position (deltas)
    // The last FLICK_FRAMES + 1 positions while held, oldest first once full.
    int historyX_[FLICK_FRAMES + 1] = {}, historyY_[FLICK_FRAMES + 1] = {};
    int historyCount_ = 0;
    // The last tap, for double taps. sinceTap_ counts frames from its release (saturating).
    int tapX_ = 0, tapY_ = 0, sinceTap_ = 1 << 20;
    bool secondTap_ = false; // this touch came down within the double-tap window and distance

    void remember(int x, int y);
    // The speed over the last FLICK_FRAMES held frames, if at least the flick speed.
    bool releaseVelocity(Vector2 &velocity) const;
};

} // namespace input

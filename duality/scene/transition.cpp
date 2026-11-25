#include "duality/scene/transition.h"

#include "duality/core/assert.h"

#include <algorithm>

namespace {
constexpr int COVERED = 256;
constexpr int MAX_FRAMES = 0xFFFF;
} // namespace

Transition Transition::make(Kind kind, int frames, Fade to)
{
    DL_ASSERT(frames >= 1 && frames <= MAX_FRAMES, "Transition: %d frames (1..%d)", frames, MAX_FRAMES);
    Transition t;
    t.kind = kind;
    t.to = to;
    t.outFrames = t.inFrames = uint16_t(frames);
    return t;
}

Transition Transition::in(int frames) const
{
    DL_ASSERT(frames >= 0 && frames <= MAX_FRAMES, "Transition::in: %d frames (0..%d)", frames, MAX_FRAMES);
    Transition t = *this;
    t.inFrames = uint16_t(frames);
    return t;
}

bool TransitionPlayer::start(const Transition &t)
{
    DL_ASSERT(t.kind != Transition::Kind::Cut && t.outFrames > 0, "TransitionPlayer::start: a cut has no \"out\"");
    if (phase_ == Phase::Out)
        return false;
    const int now = covered(); // 0 unless turning around during "in"
    t_ = t;
    phase_ = Phase::Out;
    frame_ = (now * t.outFrames + COVERED - 1) / COVERED; // the first frame at least as covered as now
    return true;
}

bool TransitionPlayer::step()
{
    switch (phase_)
    {
    case Phase::None:
        return false;
    case Phase::Out:
        if (frame_ < t_.outFrames)
            frame_++;
        return frame_ >= t_.outFrames;
    case Phase::In:
        if (++frame_ >= t_.inFrames)
            phase_ = Phase::None;
        return false;
    }
    return false;
}

void TransitionPlayer::beginIn() { beginIn(t_); }

void TransitionPlayer::beginIn(const Transition &t)
{
    t_ = t;
    frame_ = 0;
    phase_ = t.kind != Transition::Kind::Cut && t.inFrames > 0 ? Phase::In : Phase::None;
}

int TransitionPlayer::covered() const
{
    switch (phase_)
    {
    case Phase::None:
        return 0;
    case Phase::Out:
        return frame_ * COVERED / t_.outFrames;
    case Phase::In:
        return COVERED - frame_ * COVERED / t_.inFrames;
    }
    return 0;
}

void TransitionPlayer::apply(ScreenEffects &e) const
{
    if (!active())
        return;
    const int c = covered();
    int level = 0; // towards black or white, 0..16
    if (t_.kind == Transition::Kind::Fade)
        level = c * MAX_BRIGHTNESS / COVERED;
    else if (t_.kind == Transition::Kind::Mosaic)
    {
        // Blocks reach 16 pixels at three quarters; the fade covers the second half.
        const int size = 1 + std::min(MAX_MOSAIC - 1, c * 20 / COVERED);
        e.mosaic = uint8_t(std::max(int(e.mosaic), size));
        level = std::max(0, (c - COVERED / 2) * MAX_BRIGHTNESS / (COVERED / 2));
    }
    if (t_.to == Fade::Black)
        e.brightness = int8_t(std::min(int(e.brightness), -level));
    else
        e.brightness = int8_t(std::max(int(e.brightness), level));
}

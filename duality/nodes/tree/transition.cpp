#include "duality/nodes/tree/transition.h"

#include "duality/core/assert.h"

#include <algorithm>

namespace {
constexpr int CLOSED = 256;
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

Transition Transition::iris(int frames, Vector2 centre, Fade to)
{
    Transition t = make(Kind::Iris, frames, to);
    t.centreX = int16_t(centre.x.toInt());
    t.centreY = int16_t(centre.y.toInt());
    return t;
}

Transition Transition::wipe(int frames, Side from, Fade to)
{
    Transition t = make(Kind::Wipe, frames, to);
    t.from = from;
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
    const int now = closed(); // 0 unless turning around during "in"
    t_ = t;
    phase_ = Phase::Out;
    frame_ = (now * t.outFrames + CLOSED - 1) / CLOSED; // the first frame at least as covered as now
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

int TransitionPlayer::closed() const
{
    switch (phase_)
    {
    case Phase::None:
        return 0;
    case Phase::Out:
        return frame_ * CLOSED / t_.outFrames;
    case Phase::In:
        return CLOSED - frame_ * CLOSED / t_.inFrames;
    }
    return 0;
}

void TransitionPlayer::apply(ScreenEffects &e) const
{
    if (!active())
        return;
    const int c = closed();
    int level = 0; // towards black or white, 0..16
    if (t_.kind == Transition::Kind::Fade)
        level = c * MAX_BRIGHTNESS / CLOSED;
    else if (t_.kind == Transition::Kind::Mosaic)
    {
        // Blocks reach 16 pixels at three quarters; the fade covers the second half.
        const int size = 1 + std::min(MAX_MOSAIC - 1, c * 20 / CLOSED);
        e.mosaic = uint8_t(std::max(int(e.mosaic), size));
        level = std::max(0, (c - CLOSED / 2) * MAX_BRIGHTNESS / (CLOSED / 2));
    }
    if (t_.to == Fade::Black)
        e.brightness = int8_t(std::min(int(e.brightness), -level));
    else
        e.brightness = int8_t(std::max(int(e.brightness), level));
}

void TransitionPlayer::apply(DisplayState &display, const ScreenLayout &layout, Screens screens)
{
    for (int s = 0; s < ENGINE_COUNT; s++)
        if (includes(screens, Engine(s)))
            apply(display.screens[s].effects);
    if (!active() || (t_.kind != Transition::Kind::Iris && t_.kind != Transition::Kind::Wipe))
        return;
    buffer_ ^= 1;
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!includes(screens, Engine(s)))
            continue;
        WindowMask &table = tables_[buffer_][s];
        if (t_.kind == Transition::Kind::Iris)
            window_mask::iris(t_.centreX, t_.centreY, closed(), Engine(s), layout, table);
        else
            window_mask::wipe(t_.from, closed(), Engine(s), layout, table);
        ScreenEffects &e = display.screens[s].effects;
        e.mask = &table;
        e.effect = t_.to == Fade::Black ? ColorEffect::Darken : ColorEffect::Brighten; // the backdrop, inside
        e.targets = fx_target::BACKDROP;
        e.level = MAX_EFFECT_LEVEL;
    }
}

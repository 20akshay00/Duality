#include "duality/scene/transition.h"

#include "duality/core/assert.h"
#include "duality/core/math/intrinsics.h"

#include <algorithm>
#include <initializer_list>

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

Transition Transition::iris(int frames, Vec2 centre, Fade to)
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

namespace {

constexpr int W = 256;
const uint32_t FULL_LINE = coverRun(0, 128) | uint32_t(coverRun(128, 256)) << 16; // 256 pixels: both windows

// Cover x < edge (from the left) or x >= edge (from the right) on one line.
uint32_t horizontalRun(int edge, bool fromLeft)
{
    edge = std::clamp(edge, 0, W);
    if (fromLeft ? edge >= W : edge <= 0)
        return FULL_LINE;
    return fromLeft ? coverRun(0, edge) : coverRun(edge, W);
}

int64_t squared(int64_t v) { return v * v; }

} // namespace

void TransitionPlayer::coverTable(const Transition &t, int covered, Screen screen, const ScreenLayout &layout,
                                  CoverTable &out)
{
    const int top = layout.worldTop[int(screen)], lines = layout.height;
    const int worldBottom = layout.worldTop[SCREEN_COUNT - 1] + layout.height;
    if (t.kind == Transition::Kind::Iris)
    {
        // The radius shrinks linearly from the farthest corner of either screen to 0.
        int64_t far = 0;
        for (int x : {0, W})
            for (int y : {layout.worldTop[0], worldBottom})
                far = std::max(far, squared(x - t.centreX) + squared(y - t.centreY));
        const int64_t rMax = int64_t(hw::sqrt64(uint64_t(far))) + 1;
        const int64_t r = rMax * (COVERED - covered) / COVERED;
        for (int y = 0; y < lines; y++)
        {
            const int64_t dy = top + y - t.centreY;
            if (covered >= COVERED || squared(dy) >= squared(r))
            {
                out.lines[y] = FULL_LINE;
                continue;
            }
            // Inside the circle: centreX - h <= x <= centreX + h. Cover the rest of the line.
            const int h = int(hw::sqrt64(uint64_t(squared(r) - squared(dy))));
            const int left = t.centreX - h, right = t.centreX + h + 1;
            if (left >= W || right <= 0) // the circle's run is off this screen
            {
                out.lines[y] = FULL_LINE;
                continue;
            }
            const uint16_t win0 = left > 0 ? coverRun(0, left) : 0;
            const uint16_t win1 = right < W ? coverRun(right, W) : 0;
            out.lines[y] = win0 | uint32_t(win1) << 16;
        }
    }
    else // wipe
    {
        const int span = worldBottom - layout.worldTop[0]; // both screens and the gap, for Top / Bottom
        for (int y = 0; y < lines; y++)
            switch (t.from)
            {
            case Side::Left:
                out.lines[y] = horizontalRun(W * covered / COVERED, true);
                break;
            case Side::Right:
                out.lines[y] = horizontalRun(W - W * covered / COVERED, false);
                break;
            case Side::Top:
            case Side::Bottom:
            {
                const int wy = top + y - layout.worldTop[0];
                const int edge = span * covered / COVERED;
                const bool in = t.from == Side::Top ? wy < edge : wy >= span - edge;
                out.lines[y] = in ? FULL_LINE : 0;
                break;
            }
            }
    }
    out.lines[lines] = out.lines[0]; // the HBlank after the last line copies one more
}

void TransitionPlayer::apply(DisplayState &display, const ScreenLayout &layout)
{
    for (ScreenState &s : display.screens)
        apply(s.effects);
    if (!active() || (t_.kind != Transition::Kind::Iris && t_.kind != Transition::Kind::Wipe))
        return;
    buffer_ ^= 1;
    for (int s = 0; s < SCREEN_COUNT; s++)
    {
        CoverTable &table = tables_[buffer_][s];
        coverTable(t_, covered(), Screen(s), layout, table);
        ScreenEffects &e = display.screens[s].effects;
        e.cover = &table;
        e.effect = t_.to == Fade::Black ? ColorEffect::Darken : ColorEffect::Brighten; // the backdrop, inside
        e.targets = fx_target::BACKDROP;
        e.level = MAX_EFFECT_LEVEL;
    }
}

// A ghost over the DSi camera's live picture, which stays where it is in the room while the player turns: every
// new picture says how far the view moved (turn_tracker.h), and the ghost moves the other way by as much. The
// errors add up, so the view where it took its place is remembered (remembered_view.h), and seeing that again
// puts it right.
//
// The first test of docs/engine-pieces-plan.md, E10d. A puts the ghost in the middle, B stops its floating,
// which shows how well it is held, X stops the correction. The log gets one line every 64 pictures.

#pragma once

#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/core/math/scalar/trig.h"
#include "duality/core/random.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/live_camera.h"
#include "remembered_view.h"
#include "turn_tracker.h"

#include <algorithm>
#include <cstdlib>

/// A ghost that floats at a place in the room.
class Ghost : public Sprite2D
{
    DL_NODE(Ghost, Sprite2D)

public:
    void ready() override
    {
        camera::open(camera::Side::Outer);
        if (!camera::available())
            debug::printAt(12, 6, "This needs a DSi.");
        debug::printAt(20, 1, "A: ghost to the middle");
        debug::printAt(21, 1, "B: floating on / off");
        debug::printAt(22, 1, "X: remembered view on / off");
    }

    void process() override
    {
        if (input::pressed(input::Button::A))
            appearAt(0, 0);
        if (input::pressed(input::Button::B))
            floats_ = !floats_;
        if (input::pressed(input::Button::X))
            remembers_ = !remembers_;
        if (camera::newPicture())
            followPicture();
        else if (remembers_ && view_.looking()) // not in a new picture's frame, which has the tracker's work
            lookForView();
        glide();
        fade();
        show();
    }

private:
    static constexpr int UNIT = TurnTracker::UNIT;
    static constexpr int GUESSES = 3;      // pictures without a sure shift before the ghost fades
    static constexpr int SURE_AGAIN = 3;   // sure pictures before it comes back
    static constexpr int AWAY_FRAMES = 900; // out of view this long, it comes to the player
    static constexpr int HIDDEN_PICTURES = 40; // after being lost, sure pictures to know the view again in
    static constexpr int LOOK_ROWS = 1;     // of the search for the remembered view, in a frame
    static constexpr int PICTURES = 64;    // in a log line

    void followPicture()
    {
        const uint32_t before = platform::ticks();
        const TurnTracker::Shift shift = tracker_.follow(camera::pixels());
        const uint32_t micros = platform::ticksToMicros(platform::ticks() - before);

        unsure_ = shift.sure ? 0 : unsure_ + 1;
        sure_ = shift.sure ? sure_ + 1 : 0;
        if (unsure_ <= GUESSES) // a short gap: go on at the last speed
        {
            x_ -= shift.dx;
            y_ -= shift.dy;
        }

        if (shift.sure && remembers_)
        {
            if (!view_.saved()) // the first picture with enough detail since the ghost took its place
            {
                if (view_.remember(camera::pixels()))
                    viewX_ = x_ + glideX_, viewY_ = y_ + glideY_;
            }
            else if (!view_.looking())
            {
                view_.startLooking(camera::pixels());
                lookedX_ = x_ + glideX_;
                lookedY_ = y_ + glideY_;
            }
        }

        totalMicros_ += micros;
        slowest_ = std::max(slowest_, micros);
        lost_ += !shift.sure;
        debug::printAt(12, 1, "%-10s %5u us", shift.sure ? "following" : "lost", unsigned(micros));
        if (++pictures_ == PICTURES)
        {
            debug::log("tracker: %u us, slowest %u; lost %d of %d pictures; view known %d times, search %u us a frame, "
                       "largest correction %d px",
                       unsigned(totalMicros_ / PICTURES), unsigned(slowest_), lost_, PICTURES, known_,
                       unsigned(slowestLook_), largestFix_);
            pictures_ = lost_ = known_ = largestFix_ = 0;
            totalMicros_ = slowest_ = slowestLook_ = 0;
        }
    }

    void lookForView()
    {
        const uint32_t before = platform::ticks();
        const bool done = view_.look(LOOK_ROWS);
        slowestLook_ = std::max(slowestLook_, platform::ticksToMicros(platform::ticks() - before));
        if (!done)
            return;
        debug::printAt(16, 1, "%-20s", view_.found() ? "knows this view" : "");
        if (!view_.found())
            return;
        // The picture searched is a few frames old: what the ghost was off by then is what it is off by now.
        glideX_ += viewX_ - view_.dx() - lookedX_;
        glideY_ += viewY_ - view_.dy() - lookedY_;
        known_++;
        largestFix_ = std::max(largestFix_, std::max(std::abs(glideX_), std::abs(glideY_)) / UNIT);
        knownNow_ = true;
    }

    // Takes a correction in small steps while the ghost shows, at once while it doesn't.
    void glide()
    {
        const auto part = [this](int left) { return alpha_ == 0 || std::abs(left) < 8 ? left : left / 8; };
        const int x = part(glideX_), y = part(glideY_);
        x_ += x, glideX_ -= x;
        y_ += y, glideY_ -= y;
    }

    void fade()
    {
        const bool outside = std::abs(x_) > (128 + 32) * UNIT || std::abs(y_) > (96 + 32) * UNIT;
        away_ = outside ? away_ + 1 : 0;
        const bool tooFar = away_ >= AWAY_FRAMES;
        if (unsure_ > GUESSES || tooFar)
            lostPlace_ = true;
        else if (knownNow_)
            lostPlace_ = false;
        knownNow_ = false;
        alpha_ = std::clamp(alpha_ + (lostPlace_ ? -8 : 8), 0, SOLID);

        // Hidden: its view may still come up; after a while, or with none to know, a new place.
        const bool mayBeKnown = remembers_ && view_.saved() && !tooFar;
        if (lostPlace_ && alpha_ == 0 && sure_ >= (mayBeKnown ? HIDDEN_PICTURES : SURE_AGAIN))
            appearAt(Random::game().range(-70, 71), Random::game().range(-40, 41));
    }

    void appearAt(int x, int y)
    {
        x_ = x * UNIT;
        y_ = y * UNIT;
        glideX_ = glideY_ = away_ = 0;
        lostPlace_ = false;
        view_.forget(); // the next sure picture is remembered
    }

    void show()
    {
        age_++;
        Vector2 at{fx12::fromRaw(x_ * (4096 / UNIT)) + 128, fx12::fromRaw(y_ * (4096 / UNIT)) + 96};
        if (floats_)
        {
            at.x += sinFx(age_ * 190 & 0x7FFF) * 6;
            at.y += sinFx(age_ * 310 & 0x7FFF) * 5;
        }
        position = at;
        frame = age_ / 10 & 3;
        modulate.alpha = uint8_t(alpha_);
        visible = alpha_ > 0;
        debug::printAt(14, 1, "%-20s", away_ == 0 ? "" : x_ < -128 * UNIT ? "<-- to the left" :
                                       x_ > 128 * UNIT ? "to the right -->" : y_ < 0 ? "above" : "below");
    }

    static constexpr int SOLID = 224; // a little see-through

    TurnTracker tracker_;
    RememberedView view_;
    int viewX_ = 0, viewY_ = 0;     // where the ghost was when its view was remembered
    int lookedX_ = 0, lookedY_ = 0; // and when the picture being searched came
    int glideX_ = 0, glideY_ = 0;   // the correction still to take
    int x_ = 0, y_ = 0; // from the middle of the screen, in UNITs
    int unsure_ = 0, sure_ = 0, away_ = 0, alpha_ = 0, age_ = 0;
    int pictures_ = 0, lost_ = 0;
    uint32_t totalMicros_ = 0, slowest_ = 0;
    int known_ = 0, largestFix_ = 0;
    uint32_t slowestLook_ = 0;
    bool floats_ = true, remembers_ = true, lostPlace_ = false, knownNow_ = false;
};

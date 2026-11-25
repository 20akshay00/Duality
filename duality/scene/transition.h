// Scene transitions (step 8b; docs/transitions.html, sections 4 and 6).
//
//     tree().changeScene("catcher", Transition::fade(20));            // to black and back
//     tree().changeScene("credits", Transition::fade(20, Fade::White));
//     tree().changeScene("catcher", Transition::mosaic(30));          // pixelate, then fade
//     tree().changeScene("catcher", Transition::fade(20).in(10).keepMusic());
//     tree().changeScene("catcher", Transition::iris(24, play->globalPosition()));
//     tree().changeScene("catcher", Transition::wipe(20, Side::Left));
//
// A transition closes the screen over `outFrames`, the scene is swapped while the
// screen is covered (its uploads are never seen), and it opens over `inFrames`:
//
//   out   the old scene runs, but its input is muted; the music fades out over
//         the same frames (unless keepMusic); the effect closes.
//   swap  on the frame the screen is covered, SceneTree::applySceneChange loads
//         the new scene at the end of that frame.
//   in    the new scene runs with input; the effect opens.
//
// Fade and mosaic use master brightness and mosaic, so they leave the colour
// effect (a scene's dim) alone. Iris and wipe cover the screen with windows 0 and
// 1, darkening (or brightening) the backdrop inside them; they take over the
// colour effect, so a scene's dim is lifted while they run (step 8c).
//
// TransitionPlayer is the state machine; SceneTree owns one and drives it.

#pragma once

#include "duality/core/math/vec2.h"
#include "duality/platform/display_state.h"

#include <cstdint>

enum class Fade : uint8_t
{
    Black,
    White,
};

// Where a wipe's cover comes in from.
enum class Side : uint8_t
{
    Left,
    Right,
    Top,    // of the top screen: across both screens, in world space
    Bottom, // of the bottom screen
};

struct Transition
{
    enum class Kind : uint8_t
    {
        Cut,    // no effect: the scene changes at the end of the frame
        Fade,   // master brightness to black or white
        Mosaic, // blocks growing to 16 pixels, then a fade over the second half
        Iris,   // a circle closing on a world point, across both screens
        Wipe,   // a straight edge sweeping in from one side
    };

    Kind kind = Kind::Cut;
    Fade to = Fade::Black;
    uint16_t outFrames = 0, inFrames = 0;
    bool keepsMusic = false;
    int16_t centreX = 128, centreY = 224; // iris: world pixels (default: between the screens)
    Side from = Side::Left;               // wipe

    static Transition cut() { return {}; }
    static Transition fade(int frames, Fade to = Fade::Black) { return make(Kind::Fade, frames, to); }
    static Transition mosaic(int frames, Fade to = Fade::Black) { return make(Kind::Mosaic, frames, to); }
    static Transition iris(int frames, Vec2 centre, Fade to = Fade::Black);
    static Transition iris(int frames, Fade to = Fade::Black) { return make(Kind::Iris, frames, to); }
    static Transition wipe(int frames, Side from = Side::Left, Fade to = Fade::Black);

    // Options, chained: a different "in" length; music not faded out.
    Transition in(int frames) const;
    Transition keepMusic() const
    {
        Transition t = *this;
        t.keepsMusic = true;
        return t;
    }

private:
    static Transition make(Kind kind, int frames, Fade to);
};

class TransitionPlayer
{
public:
    enum class Phase : uint8_t
    {
        None,
        Out,
        In,
    };

    // Start closing. During "in" the new transition starts from how far the screen
    // is covered now (it turns around). Refused (false) during "out": the first
    // request wins. Needs outFrames > 0.
    bool start(const Transition &t);

    // One frame. Returns true on the frame the screen is fully covered: the scene
    // swap is due (at the end of this frame).
    bool step();

    // After the swap: open over the transition's inFrames (none: done).
    void beginIn();
    // Open over `t.inFrames` without having closed (a cut that fades in).
    void beginIn(const Transition &t);

    void cancel() { phase_ = Phase::None; }

    Phase phase() const { return phase_; }
    bool active() const { return phase_ != Phase::None; }
    const Transition &transition() const { return t_; }

    // How far the screen is covered: 0 (open) .. 256 (covered).
    int covered() const;

    // The transition's effect on one screen's effects (the scene's): brightness
    // towards the fade's colour (the further of the two wins), mosaic at least the
    // transition's. (Fade and mosaic; an iris's or wipe's cover needs the overload below.)
    void apply(ScreenEffects &e) const;

    // Over both screens, including an iris's or wipe's cover: its tables are
    // computed here, into one of two buffers in turn (the DS reads the last frame's
    // while this one is written).
    void apply(DisplayState &display, const ScreenLayout &layout);

    // The table of one screen for a cover `covered` (0..256) of transition t.
    static void coverTable(const Transition &t, int covered, Screen screen, const ScreenLayout &layout,
                           CoverTable &out);

private:
    Transition t_;
    Phase phase_ = Phase::None;
    int frame_ = 0;
    CoverTable tables_[2][SCREEN_COUNT];
    int buffer_ = 0;
};

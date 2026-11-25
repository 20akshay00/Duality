// Scene transitions (step 8b; docs/transitions.html, sections 4 and 6).
//
//     tree().changeScene("catcher", Transition::fade(20));            // to black and back
//     tree().changeScene("credits", Transition::fade(20, Fade::White));
//     tree().changeScene("catcher", Transition::mosaic(30));          // pixelate, then fade
//     tree().changeScene("catcher", Transition::fade(20).in(10).keepMusic());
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
// The effects use master brightness (fade) and mosaic, so they leave the colour
// effect (a scene's dim) alone. Iris and wipe: step 8c.
//
// TransitionPlayer is the state machine; SceneTree owns one and drives it.

#pragma once

#include "duality/platform/display_state.h"

#include <cstdint>

enum class Fade : uint8_t
{
    Black,
    White,
};

struct Transition
{
    enum class Kind : uint8_t
    {
        Cut,    // no effect: the scene changes at the end of the frame
        Fade,   // master brightness to black or white
        Mosaic, // blocks growing to 16 pixels, then a fade over the second half
    };

    Kind kind = Kind::Cut;
    Fade to = Fade::Black;
    uint16_t outFrames = 0, inFrames = 0;
    bool keepsMusic = false;

    static Transition cut() { return {}; }
    static Transition fade(int frames, Fade to = Fade::Black) { return make(Kind::Fade, frames, to); }
    static Transition mosaic(int frames, Fade to = Fade::Black) { return make(Kind::Mosaic, frames, to); }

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
    // transition's.
    void apply(ScreenEffects &e) const;

private:
    Transition t_;
    Phase phase_ = Phase::None;
    int frame_ = 0;
};

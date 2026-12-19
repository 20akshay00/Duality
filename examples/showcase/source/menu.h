// The hub's menu (scenes/menu.scene.json, the bottom screen): four buttons, one per
// vignette, each opening with a different transition. The background ripples (a WaveEffect under it).
// Moving between the buttons and choosing one make chip sounds (sounds/ui/*.sfx.json: the DS's own
// tone channels, no samples). L switches the language between English and French (strings.csv): the
// labels' text is a key of it, so they follow by themselves.

#pragma once

#include "look.h"

#include "language.h"

#include "duality/audio/audio.h"

/// The menu: starts a vignette.
class Menu : public Node2D
{
    DL_NODE(Menu, Node2D)

public:
    void ready() override
    {
        setLook(rgb15(2, 1, 6));
        // The hub's tune, a recording streamed from the ROM's files (sounds/music/hub.ogg);
        // coming back from a vignette, it's already playing and goes on.
        audio::playMusic("music/hub", 30);
        readyFrame_ = audio::frame();
    }

    void process() override { switchLanguageOnL(); }

    /// A button took the focus: a short blip (not for the first button's, as the menu opens).
    void onFocusMoved()
    {
        if (audio::frame() != readyFrame_)
            audio::play("ui/move");
    }

    /// Lantern: one cave across both screens, opened with an iris.
    void onLantern() { audio::play("ui/select"); app::stage().changeScene("lantern", Transition::iris(30)); }
    /// Mirror: the lake, sliding in from the top.
    void onMirror() { audio::play("ui/select"); app::stage().changeScene("mirror", Transition::slide(24, Side::Top)); }
    /// Drift: the track on top and the radar below, sliding in from the right.
    void onDrift() { audio::play("ui/select"); app::stage().changeScenes("drift", "radar", Transition::slide(20, Side::Right)); }
    /// Paint: one canvas on both screens, fading in.
    void onPaint() { audio::play("ui/select"); app::stage().changeScene("paint", Transition::fade(16)); }
    /// Swarm: 300 sprites drawn through the 3D engine on top; the menu stays below.
    void onSwarm() { audio::play("ui/select"); app::stage().changeScene("swarm", Transition::fade(16)); }

private:
    uint32_t readyFrame_ = 0;
};

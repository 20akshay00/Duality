// The hub's menu (scenes/menu.scene.json, the bottom screen): four buttons, one per
// vignette, each opening with a different transition. The background ripples (a WaveEffect under it).

#pragma once

#include "look.h"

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
    }

    /// Lantern: one cave across both screens, opened with an iris.
    void onLantern() { app::stage().changeScene("lantern", Transition::iris(30)); }
    /// Mirror: the lake, sliding in from the top.
    void onMirror() { app::stage().changeScene("mirror", Transition::slide(24, Side::Top)); }
    /// Drift: the track on top and the radar below, sliding in from the right.
    void onDrift() { app::stage().changeScenes("drift", "radar", Transition::slide(20, Side::Right)); }
    /// Paint: one canvas on both screens, fading in.
    void onPaint() { app::stage().changeScene("paint", Transition::fade(16)); }
};

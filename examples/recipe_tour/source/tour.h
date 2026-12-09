// The tour: a label on the bottom screen that names the step and, after a while, fades both screens to the
// next step's pair of scenes. Each top scene names its own VRAM recipe, so every step changes the recipe
// under the fade (SceneStage::changeScenes).

#pragma once

#include "duality/app.h"
#include "duality/nodes/2d/canvas/label.h"
#include "duality/nodes/tree/tween.h"

struct TourStep
{
    const char *top, *bottom, *caption;
};

inline constexpr TourStep TOUR[] = {
    {"dual_top", "dual_bottom", "3DDual: 3D on both screens"},
    {"room", "caption", "3DViewport: render-to-texture"},
    {"spheres", "caption", "3DMultipass: 3072 polygons"},
    {"echo", "caption", "3DEcho: motion blur"},
    {"plain", "caption", "3D: a wave on the 3D layer"},
};
inline constexpr int TOUR_STEPS = int(sizeof TOUR / sizeof TOUR[0]);
inline int tourStep = 0; // survives the scene changes

/// Names the tour's step, then moves both screens on to the next step.
class Tour : public Label
{
    DL_NODE(Tour, Label)

public:
    /// How many frames each step stays on screen (60 frames: a second).
    int stepFrames = 240;

    void ready() override
    {
        format("%d/%d %s", tourStep + 1, TOUR_STEPS, TOUR[tourStep].caption);
        createTween().tweenInterval(stepFrames).tweenCallback<&Tour::next>(this);
    }

    /// Fades both screens to the next step's scenes.
    void next()
    {
        tourStep = (tourStep + 1) % TOUR_STEPS;
        app::stage().changeScenes(TOUR[tourStep].top, TOUR[tourStep].bottom, Transition::fade(20));
    }
};

#include "duality/nodes/2d/compositor/screen_environment.h"

#include "duality/core/assert.h"
#include "duality/nodes/tree/scene_tree.h"
#include "duality/render/2d/screen_effects.h"

#include <algorithm>

DL_TYPE(ScreenEnvironment,
        DL_FIELD(screens),
        DL_FIELD(brightness),
        DL_FIELD(fade),
        DL_FIELD(fadeLabels),
        DL_FIELD(tint),
        DL_FIELD(mosaic),
        DL_FIELD(backdrop),
        DL_FIELD(echo),
        DL_FIELD(ambientLightColor),
        DL_FIELD(clearColor),
        DL_FIELD(fogEnabled),
        DL_FIELD(fogLightColor),
        DL_FIELD(fogDepthBegin),
        DL_FIELD(fogDepthEnd),
        DL_FIELD(edgeMarking),
        DL_FIELD(edgeColor),
        DL_FIELD(antialiasing),
        DL_FIELD(alphaScissorThreshold),
        DL_FIELD(wBuffer),
        DL_FIELD(toonShadowColor),
        DL_FIELD(toonLightColor),
        DL_FIELD(toonThreshold),
        DL_FIELD(highlightColor),
        DL_FIELD(highlightThreshold));

bool ScreenEnvironment::appliesTo(Engine engine) const
{
    const SceneTree *t = tree();
    if (t && t->singleScreen())
        return t->engine() == engine; // a one-screen scene: its own screen
    return includes(screens, engine);
}

// Every frame: a scene change resets the screen effects, and the properties may be tweened.
void ScreenEnvironment::engineProcess()
{
    DL_ASSERT(echo <= 0 || appliesTo(Engine::Main),
              "'%s': only the main engine can echo; this one is on the sub engine's screen (swap the screens)",
              name());
    for (Engine e : {Engine::Main, Engine::Sub})
    {
        if (!appliesTo(e))
            continue;
        screen::setBrightness(e, std::clamp(brightness, -MAX_BRIGHTNESS, MAX_BRIGHTNESS));
        const int level = std::min(MAX_EFFECT_LEVEL, fade < 0 ? -fade : fade);
        const uint8_t layers = uint8_t(screen::Layers::Game | (fadeLabels ? screen::Layers::Labels : 0));
        if (fade < 0)
            screen::dim(e, level, layers);
        else
            screen::brighten(e, level, layers);
        screen::setMosaic(e, std::clamp(mosaic, 1, MAX_MOSAIC));
        screen::setTint(e, tint);
        screen::setBackdrop(e, backdrop);
        if (e == Engine::Main)
            screen::setEcho(e, std::clamp(echo, 0, 15));
    }
}

void ScreenEnvironment::engineExitTree()
{
    for (Engine e : {Engine::Main, Engine::Sub})
        if (appliesTo(e))
            screen::reset(e);
    Node::engineExitTree();
}

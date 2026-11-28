// Changing a screen's plan (platform/screen_plan.h, docs/screen-plan.html): the screen's
// background VRAM is laid out again, so everything in it is uploaded again by its owner.
//
//     screen_plan::change(Engine::Main, plan);   // the SceneStage calls it, the screen covered
//
// The platform empties the layers and the tile pool; then the background textures in use on
// that screen upload their tiles again (Texture::relayout), the labels their tiles
// (label_text::relayout), the debug text its font. Owners outside render/ (a Keyboard) see
// the screen's generation change and upload theirs. The renderer asks current() which layer
// a node's `layer` name is.

#pragma once

#include "duality/platform/display_state.h"
#include "duality/platform/screen_plan.h"

#include <cstdint>

namespace screen_plan {

// Lay the screen out for `plan` and upload everything again (nothing, if it's the plan already).
void change(Engine engine, const ScreenPlan &plan);
const ScreenPlan &current(Engine engine);
// +1 at every change: owners of tile-pool runs (a Keyboard) compare it with theirs.
uint32_t generation(Engine engine);

} // namespace screen_plan

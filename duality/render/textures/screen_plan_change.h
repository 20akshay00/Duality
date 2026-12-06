// Changing a screen's plan (platform/screen_plan.h, docs/learning/screen-plan.html) or the console's VRAM
// recipe (platform/vram_recipe.h, docs/learning/3d.html): video memory is laid out again, so everything
// in it is uploaded again by its owner.
//
//     screen_plan::change(Engine::Main, plan);             // the SceneTree calls it, the screen covered
//     screen_plan::change(recipe, mainPlan, subPlan);      // the main engine's scene, or SceneStage
//
// A plan change empties the screen's layers and tile pool; then the background textures in use
// on that screen upload their tiles again (Texture::relayout), the labels their tiles
// (label_text::relayout), the debug text its font. A recipe change maps the banks anew first and
// empties both engines' sprite memory too: the sprite textures in use upload again
// (Texture::reuploadSprites) and the extended palettes are copied into their new banks. Owners
// outside render/ (a Keyboard, the renderer's bitmap sprites) see the generations change and
// upload theirs. The renderer asks current() which layer a node's `layer` name is.

#pragma once

#include "duality/platform/display_state.h"
#include "duality/platform/screen_plan.h"
#include "duality/platform/vram_recipe.h"

#include <cstdint>

namespace screen_plan {

// Lay the screen out for `plan` and upload everything again (nothing, if it's the plan already).
void change(Engine engine, const ScreenPlan &plan);
// The whole console: a recipe and both engines' plans (nothing that is already so changes).
// Panics, with the reason, if a plan doesn't fit what the recipe gives its engine.
void change(const VramRecipe &recipe, const ScreenPlan &mainPlan, const ScreenPlan &subPlan);

const ScreenPlan &current(Engine engine);
const VramRecipe &recipe();
const VramAssignment &vram(); // what the recipe gives each user (assignVram)

// +1 at every change of the engine's layout (plan or recipe): owners of tile-pool runs (a
// Keyboard) compare it with theirs.
uint32_t generation(Engine engine);
// +1 at every recipe change: owners of sprite memory runs compare it with theirs.
uint32_t recipeGeneration();

} // namespace screen_plan

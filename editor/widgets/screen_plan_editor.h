// The screen plan's fields (platform/screen_plan.h, docs/learning/screen-plan.html): for each of BG0..BG3
// the role (the ones that layer can take) and an Image or Bitmap layer's name, with the VRAM
// recipe it is checked with, what the plan leaves for the tile pool, or why it doesn't fit. Used
// by the project settings (the project's plan) and the canvas toolbar (a scene's own).

#pragma once

#include "duality/asset_pipeline/project/screen_plan_file.h"
#include "duality/asset_pipeline/project/vram_recipe_file.h"

#include <string>

// Draws the fields for `spec`; true when it changed (a role picked, a name edited and left).
// `problem`: why the plan doesn't fit `recipe`'s memory on either screen ("" if it does).
bool drawScreenPlanEditor(ScreenPlanSpec &spec, const VramRecipe &recipe, std::string &problem);

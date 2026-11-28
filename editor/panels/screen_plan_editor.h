// The screen plan's fields (platform/screen_plan.h, docs/screen-plan.html): for each of BG0..BG3
// the role (the ones that layer can take) and an Image or Bitmap layer's name, with what the
// plan leaves for the tile pool, or why it doesn't fit. Used by the project settings (the
// project's plan) and the canvas toolbar (a scene's own).

#pragma once

#include "duality/tools/screen_plan_file.h"

#include <string>

// Draws the fields for `spec`; true when it changed (a role picked, a name edited and left).
// `problem`: why the plan doesn't fit ("" if it does).
bool drawScreenPlanEditor(ScreenPlanSpec &spec, std::string &problem);

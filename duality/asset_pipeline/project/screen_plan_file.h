// A screen plan as written in project.json and scene files (platform/screen_plan.h,
// docs/learning/screen-plan.html). PC only.
//
//     "screenPlan": { "BG0": "Off", "BG1": "Labels", "BG2": "Bitmap Paint", "BG3": "Image Ground" }
//
// Each BG is "Off", "Debug", "Labels", or "Image NAME" / "Bitmap NAME" (a layer nodes name in
// their `layer`). A BG left out keeps the standard plan's ("Debug", "Labels", "Image Front",
// "Image Back"), or "3D" (BG0). parseScreenPlan checks which BG takes which role; whether the
// plan fits a screen's memory depends on the VRAM recipe (planProblem, tools/vram_recipe_file.h).

#pragma once

#include "duality/platform/screen_plan.h"
#include "third_party/nlohmann/json.hpp"

#include <string>

struct ScreenPlanSpec
{
    LayerRole roles[BG_COUNT] = {LayerRole::Debug, LayerRole::Labels, LayerRole::Image, LayerRole::Image};
    std::string names[BG_COUNT] = {"", "", "Front", "Back"};
    bool operator==(const ScreenPlanSpec &) const = default;
};

// False, with the reason, if it isn't a valid plan.
bool parseScreenPlan(const nlohmann::ordered_json &value, ScreenPlanSpec &out, std::string &error);
nlohmann::ordered_json screenPlanJson(const ScreenPlanSpec &spec);
ScreenPlan toScreenPlan(const ScreenPlanSpec &spec);
// "Off", "Debug", "Labels", "Image", "Bitmap", "3D".
const char *roleName(LayerRole role);

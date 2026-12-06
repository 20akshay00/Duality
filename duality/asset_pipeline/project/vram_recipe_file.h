// A VRAM recipe as written in project.json and scene files (platform/vram_recipe.h,
// docs/learning/3d.html section 5). PC only.
//
//     "vramRecipe": "3D"                                   a built-in one: 2D, 3D, 3DBigTextures, 3DAllVram
//     "vramRecipe": { "A": "Textures 0", "B": "MainBg", "C": "SubBg", "D": "SubSprites",
//                     "E": "MainSprites", "F": "MainSpriteExtPalettes", "G": "TexturePalettes",
//                     "H": "SubBgExtPalettes", "I": "SubSpriteExtPalettes" }      a game's own
//
// A bank is "USE" or "USE OFFSET" (bankUseName's names; offset 0-3, default 0); banks left out
// are Off. A game's own recipe must pass the hardware's rules (recipeProblem): the problem is the
// error.

#pragma once

#include "duality/platform/screen_plan.h"
#include "duality/platform/vram_recipe.h"
#include "third_party/nlohmann/json.hpp"

#include <string>

// False, with the reason, if it isn't a valid recipe.
bool parseVramRecipe(const nlohmann::ordered_json &value, VramRecipe &out, std::string &error);
// A built-in recipe as its name, a game's own as the object (Off banks left out).
nlohmann::ordered_json vramRecipeJson(const VramRecipe &recipe);
// The built-in recipe's name, or "custom".
std::string vramRecipeLabel(const VramRecipe &recipe);

// Why `plan` doesn't fit what `recipe` gives `engine` (layoutVram), or "" if it does.
std::string planProblem(const ScreenPlan &plan, const VramRecipe &recipe, Engine engine);

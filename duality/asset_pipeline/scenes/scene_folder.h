// The scene run (docs/learning/scenes.html, section 6): a game's scene files, its maps' and models' scenes into
// the generated scenes.cpp, and its fonts into fonts.cpp. Each scene is checked against everything it
// may name: the other scenes, the fonts, the art and sound folders' names, the maps' layers, the
// materials and the models' meshes. Materials and models' mesh names are registered only while it runs.
//
//     static const uint8_t level1_bytes[] = { ... };
//     DL_SCENE(level1, level1_bytes);
//     extern const char *const dlStartScene = "level1";   // read by the engine's main()
//     void dlStartLocalPlay() { ... }   // links local wireless, if a scene has a LocalSession

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"

#include <string>
#include <vector>

struct SceneRunInputs
{
    std::vector<std::string> sceneFiles; // NAME.scene.json
    std::vector<std::string> fontFiles;  // NAME.font.json
    std::string artRoot, soundRoot, mapRoot, materialRoot, modelRoot, effectRoot; // empty: the game has none
    std::string keyframeRoot; // animations/: an AnimationPlayer's library names a model or a file there
    std::string modelCosts; // the model run's NAME.costs.json (asset_costs.h); empty: budgets without models
    std::string start;      // START_SCENE; empty: the only scene there is
    std::string startOther; // START_SCENE_OTHER, a one-screen scene for the other screen; empty: none
    bool lowProcessorMode = false; // LOW_PROCESSOR_MODE: the game starts with idle frames on
    std::string stringsFile; // strings.csv: Label text shaped like a key is checked against it; empty or missing: none
};

// "scenes/level1.scene.json" -> "level1"; "" for a path that isn't NAME.scene.json.
std::string sceneName(const std::string &path);

// The scenes' .cpp, with the fonts' problems among its errors; the fonts' .cpp into `fontsCpp`. Each
// scene file's budget (scene_budget.h) is checked: textures that don't fit are errors, a frame near the
// polygon limit a warning, and a 3D scene's totals a line of the report.
GeneratedCpp makeScenesCpp(const SceneRunInputs &in, std::string &fontsCpp);

// The particle effect converter (3D-21): effects/NAME.effect.json files into ParticleEffects
// (render/3d/particles/particle_effect.h). PC only: dlscene writes the generated effects.cpp from them, one global
// ParticleEffect each, its layers as constant data.
//
//     // effects/fire.effect.json: "layers" is required, every layer key but "name" optional
//     { "texture": "sparks",                     // an art name; its frames are the layers' frames
//       "layers": [
//         { "name": "embers",
//           "rate": 40, "burst": 0,              // per second; or a burst when started (rate 0)
//           "shape": "Sphere", "radius": 0.2, "surfaceOnly": false, "lineEnd": [0, 1, 0],
//           "direction": [0, 1, 0], "spread": 20, // degrees, 0 .. 180
//           "speed": 2, "speedSpread": 0.5, "radialSpeed": 0,
//           "lifetime": 1, "lifetimeSpread": 0.2, "gravity": [0, -2, 0], "drag": 0.5,
//           "size": [[0, 0.3], [1, 0]],          // or one number; keys [age 0..1, value]
//           "colour": [[0, "#ffe080"], [1, "#ff2000"]], // or one colour
//           "alpha": [[0, 1], [0.7, 1], [1, 0]],  // 0..1; or one number
//           "firstFrame": 0, "frameCount": 1, "frameRate": 0, "randomFirstFrame": false,
//           "blend": "Translucent", "align": "Camera", "stretch": 0, "polygonIds": [48, 63] } ] }
//
// An effect's name is its path under the folder without ".effect.json" ("magic/fire").

#pragma once

#include "duality/asset_pipeline/project/generated_cpp.h"
#include "duality/render/3d/particles/particle_layer.h"

#include <string>
#include <vector>

struct ConvertedEffect
{
    std::string name;
    std::string texture; // an art name, or empty
    std::vector<std::string> layerNames;
    std::vector<ParticleLayerData> layers; // `name` left null: layerNames hold them
};

// Every NAME.effect.json under `root`, recursively, sorted (with '/' separators).
std::vector<std::string> findEffectFiles(const std::string &root);
std::string effectName(const std::string &root, const std::string &path);

// One effect file's text. `textureNames`: the game's textures, to check "texture" against (empty: not
// checked). Problems go to `errors` as "path: error: ...".
bool parseEffect(const std::string &path, const std::string &text, const std::vector<std::string> &textureNames,
                 ConvertedEffect &out, std::vector<std::string> &errors);

// The generated effects.cpp.
std::string effectsToCpp(const std::vector<ConvertedEffect> &effects);

// Every effect under `effectRoot`, checked against the art under `artRoot`.
GeneratedCpp makeEffectsCpp(const std::string &effectRoot, const std::string &artRoot);

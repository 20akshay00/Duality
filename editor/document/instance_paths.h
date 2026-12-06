// Where a scene's instances are, once the converter has copied them in: the path of
// every instance root in the running scene, at any depth (an instance inside an
// instance too). The canvas uses it to pick what a click means: a click on a coin's
// sprite selects the coin (the instance), as in Godot.
//
// For a scene file whose node "level" places map "level1", whose object layer places
// coin scenes, the paths are { "level", "level/objects/coin1", "level/objects/coin2", ... }.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <functional>
#include <optional>
#include <set>
#include <string>

// Another scene's text by name; nullopt if there is none (as scene_converter.h's SceneSource).
using SceneTextSource = std::function<std::optional<std::string>(const std::string &name)>;

// Instances deeper than a few levels are left out (a scene that contains itself is an
// error the converter reports).
std::set<std::string> instanceRootPaths(const SceneFile &file, const SceneTextSource &sources);

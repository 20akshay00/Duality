// What a pause does to the nodes of a scene (Node's `processMode`, duality/nodes/tree/pausing.h), as the
// scene tree marks it: a node whose mode in force is not its parent's.

#pragma once

#include "editor/document/scene_queries/instance_paths.h"

#include <functional>
#include <string>

namespace process_modes {

// The mode an instanced scene's root sets ("" for none), by the scene's name. The panel asks for every row
// on every frame, so it keeps the answers.
using ModeOfScene = std::function<std::string(const std::string &sceneName)>;

// ModeOfScene's answer, read from the scene's file (through scenes whose root is an instance too).
std::string ofSceneRoot(const std::string &sceneName, const SceneTextSource &sources);

// The mode in force on `node` if it differs from its parent's (a root's from Pausable), else "".
std::string differingFromParent(const SceneFile &file, int node, const ModeOfScene &ofScene);

} // namespace process_modes

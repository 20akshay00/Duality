// Groups: names the game finds nodes by (Node::addToGroup), saved as "groups": ["burnable"] on a
// node's entry. An instance's node is also in the groups its scene gives its root; the converter
// adds the instance's own after those.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "editor/document/scene_queries/instance_paths.h"

#include <string>
#include <vector>

namespace node_groups {

// A group some node of the scene file is in, and how many of its nodes are.
struct SceneGroup
{
    std::string name;
    int nodes = 0;
};

// The groups on the node's own entry, in file order.
std::vector<std::string> own(const SceneFile &file, int node);
// For an instance node: the groups its scene (and the scenes that scene instances) give its root.
std::vector<std::string> fromInstance(const SceneFile &file, int node, const SceneTextSource &sources);
// Every group on the scene file's own entries, by name. Groups an instance gets from its scene
// aren't counted: they are set there.
std::vector<SceneGroup> inScene(const SceneFile &file);
// Why `name` can't be a group name ("" if it can).
std::string problem(const std::string &name);

} // namespace node_groups

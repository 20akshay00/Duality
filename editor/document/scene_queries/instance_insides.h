// What is inside an instance, as the scene tree shows it under the instance node,
// greyed (docs/editor-plan.md, section 5.2): the instanced scene's nodes below its root,
// and through nested instances their scenes' nodes too.
//
// For a node "level" placing map "level1", whose object layer places coin scenes:
//
//     level              (this file's node)
//       ground           path "ground"
//       objects          path "objects"
//         coin1          path "objects/coin1", instanceOf "coin"
//           sprite       path "objects/coin1/sprite"
//
// Each `path` is from the instance node, as SceneDocument::selectedInner names a node
// inside it, so selecting one in the tree selects what a click on the canvas would.

#pragma once

#include "editor/document/scene_queries/instance_paths.h"

#include <string>
#include <vector>

struct InstanceInside
{
    std::string path;       // from the instance node: "objects/coin1"
    std::string name;       // its own name: "coin1"
    std::string type;       // its type, or "instance: NAME" for an instance inside
    std::string instanceOf; // for an instance inside: the scene it places ("" otherwise)
    std::vector<InstanceInside> children;
};

// The nodes below the root of scene `sceneName`, as a tree; empty if it can't be read.
// Instances deeper than a few levels are left out, as in instanceRootPaths.
std::vector<InstanceInside> instanceInsides(const std::string &sceneName, const SceneTextSource &sources);

// The inside at `path` ("objects/coin1"), or nullptr.
const InstanceInside *findInside(const std::vector<InstanceInside> &insides, const std::string &path);
// The names the instanced scene gives the children of the node at `inner` ("": the instance's own
// children): a node added there (Godot's editable children) must be named otherwise.
std::vector<std::string> insideChildNames(const std::vector<InstanceInside> &insides, const std::string &inner);

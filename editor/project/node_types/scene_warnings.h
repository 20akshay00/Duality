// sceneWarnings: the configuration warnings (duality/asset_pipeline/scenes/configuration_warnings.h) of
// every node of an open scene, for the tree's warning marks, the inspector and Problems.
// A node's values are what the inspector shows (its instanced scenes' and this file's);
// an instance's children are in its scene, so the rules about children skip it.
//
// Plain C++ (no SDL, no ImGui).

#pragma once

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_paths.h"
#include "editor/project/node_types/type_catalog.h"

#include <string>
#include <vector>

// warnings[i]: node i's (empty if none).
std::vector<std::vector<std::string>> sceneWarnings(const SceneDocument &doc, const TypeCatalog &catalog,
                                                    const SceneTextSource &sources);

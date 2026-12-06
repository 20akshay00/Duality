// What a node's property values are, as the inspector shows them (docs/editor-plan.md,
// section 5.5): the type's defaults, then what its instanced scene sets (for an
// instance, or a node inside one), then what this file sets.
//
//     { "name": "Coin1", "instance": "coin", "props": { "position": [40, 80] } }
//
// For Coin1: the type of coin.scene.json's root (the game's Coin), `inherited` = that
// root's props, `own` = { "position": [40, 80] }.
// For "Coin1/Sprite" (inside it): coin.scene.json's Sprite node, `own` = Coin1's
// overrides["Sprite"]. Through nested instances (a map placing coins), the outer
// overrides apply on top of the inner ones.

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"
#include "editor/document/scene_queries/instance_paths.h"

#include <string>

struct NodeValues
{
    std::string type;      // its type ("" if it can't be found: a missing scene)
    std::string instanceOf; // the scene it comes from: the instanced scene ("" for a plain node)
    OrderedJson inherited = OrderedJson::object(); // set before this file (by the instanced scenes)
    OrderedJson own = OrderedJson::object();       // set by this file (props, or the instance's overrides)
};

// Node `node` of `file`, or (with `inner`) the node at that path inside the instance `node` is.
NodeValues resolveNodeValues(const SceneFile &file, int node, const std::string &inner, const SceneTextSource &sources);

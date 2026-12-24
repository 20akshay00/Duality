// Configuration warnings: what's wrong with a node's setup, as Godot's
// _get_configuration_warnings() (docs/editor-plan.md, section 4, item 6). The editor shows
// them in the scene tree, the inspector and the Problems panel.
//
// A table of rules over a node's data (its type, its property values, its children's
// types), not code in the node classes: the DS pays nothing for them (CLAUDE.md, "Tooling
// must not cost the DS space or time"). PC only (duality/asset_pipeline/). The rules:
//
//   Sprite2D, Background2D   no texture         draws nothing
//   TileMapLayer             no map             draws nothing, collides with nothing
//   AudioStreamPlayer,       no stream          plays nothing
//   its 2D and 3D kinds
//   Keyboard                 no label           the player can't see what they type
//   Button                   no Label child     shows no text (a button's text is a Label child)
//   SubViewport              no Camera3D child  draws no picture
//   CollisionObject2D        polygon < 3 points  (shape Polygon) collides with nothing
//   RayCast2D, ShapeCast2D   target (0, 0)      hits nothing
//   ShapeCast2D              a WorldBoundary, or a polygon < 3 points: hits nothing
//
// A value game code sets in ready() still counts as missing here: the editor doesn't run
// game code. Game types can't add rules yet.

#pragma once

#include "third_party/nlohmann/json.hpp"

#include <functional>
#include <string>
#include <vector>

struct WarningNode
{
    std::string type;                         // the node's type (an instance's: its scene root's)
    nlohmann::ordered_json props;             // its values as set (by the scene, its instanced scenes); unset: default
    std::vector<std::string> childTypes;      // its children's types
    bool childrenKnown = true;                // false for an instance: its children are in its scene
    std::vector<std::string> childNames;      // its children's names, in the order of childTypes
    std::string parentType;                   // its parent's type ("" for a scene's root)
};

// Is `type` `base` or derived from it?
using IsA = std::function<bool(const std::string &type, const std::string &base)>;

// The node's warnings, each a sentence ("Has no texture: it draws nothing.").
std::vector<std::string> configurationWarnings(const WarningNode &node, const IsA &isA);

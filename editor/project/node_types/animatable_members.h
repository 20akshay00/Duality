// What a keyframe track can name on a node of a given type (site/internals/gameplay-helpers.md,
// "Keyframe animations"): its properties that blend or step (numbers, vectors, angles, colours, true/false,
// choices) and its methods without arguments. For the Animation panel's "+ Track" and the Inspector's
// key buttons.
//
// Each member is named with the engine type that declares it ("position" on Node2D), which the editor's
// registry knows, so the editor can preview the track; a game type's own properties aren't offered.

#pragma once

#include "editor/project/node_types/type_catalog.h"

#include <string>
#include <vector>

struct AnimatableMember
{
    std::string type, name; // type: the engine type declaring it
    bool method = false;
};

// The node type's animatable members, base type's first.
std::vector<AnimatableMember> animatableMembers(const TypeCatalog &catalog, const std::string &nodeType);
// The engine type declaring `property` if a track can animate it on a `nodeType`; "" if not.
std::string animatableType(const TypeCatalog &catalog, const std::string &nodeType, const std::string &property);

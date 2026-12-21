// A node's property as a scene file writes it (metres, degrees, "#rrggbb", a resource's name): the
// registry's defaults for the editor (registryJson) and the running game's values for its Remote
// tree (pc_tools/remote_answers.h). PC only.
#pragma once
#include "third_party/nlohmann/json.hpp"
class Node;
struct Property;

// The property's value on `node`, read through its getter; null for a resource it doesn't hold.
nlohmann::json propertyJson(const Property &p, const Node &node);

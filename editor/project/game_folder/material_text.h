// MaterialText: one key of a materials/NAME.material.json changed in its text, as the material
// inspector edits it (panels/assets/material_panel.h). Only that key's characters change: a material
// is often written by hand, with comments, which parsing and writing it again would lose.
//
// Plain C++ (no ImGui), tested in tests/editor/project/.

#pragma once

#include "third_party/nlohmann/json.hpp"

#include <optional>
#include <string>

// `text` with the object's `key` set to `value` (added after the last one if it isn't there), or taken
// out (nullptr). Comments stay, also a removed key's. nullopt if the text isn't a JSON object.
std::optional<std::string> withMaterialValue(const std::string &text, const std::string &key,
                                             const nlohmann::ordered_json &value);

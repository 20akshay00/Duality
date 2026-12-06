// propertyLabel: a property's name as the inspector shows it, in words with capitals, as
// Godot does: "runSpeed" -> "Run Speed", "zIndex" -> "Z Index", "ySortEnabled" ->
// "Y Sort Enabled". The tooltip still names the property as code and scene files write it.

#pragma once

#include <string>

std::string propertyLabel(const std::string &name);

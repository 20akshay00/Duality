// A node's property as text, for the PC host's --print NODE:PROPERTY: when a replay ends, a session
// reads the game's state as numbers ("Wizard:position = [2.200, 1.000, 2.600]") instead of
// judging a picture. Values are written as scene files write them (metres, degrees, #rrggbb).

#pragma once

#include <string>
#include <string_view>

class Node;

namespace node_values {

// `request` is "PATH:PROPERTY", PATH from `root` as getNode() takes it ("." for the root).
// The answer is "PATH:PROPERTY = VALUE", or "PATH:PROPERTY: why not" when it can't be read.
std::string describe(const Node &root, std::string_view request);

} // namespace node_values

// The PC host's answers to the editor's Remote tree and to a program that steps the game
// (remote_messages.h): the running node trees, nodes' values, and a live edit through the registry's setter. Plain C++ (the tests compile
// it); remote_link.cpp feeds it the requests between frames.
#pragma once
#include "third_party/nlohmann/json.hpp"
#include <array>
#include <string>
#include <string_view>
#include <vector>
class Node;
struct Property;
struct TypeInfo;

namespace remote_answers {

// The trees answered about: the main engine's and the sub engine's (either may be null).
struct SceneRoots
{
    Node *main = nullptr, *sub = nullptr;
};

// One request line; the answer line without its mark.
std::string answer(const SceneRoots &roots, std::string_view request);

// The line that says where the game is (its scenes, the main engine's first; the window's x, y, width
// and height), for a restart to return to.
std::string place(const std::vector<std::string> &scenes, const std::array<int, 4> &window);

// Whether a live edit may set the property: plain values (numbers, bools, angles, vectors, enums,
// colours, text). Resources and node paths are resolved when a scene loads; a RichTextLabel's text
// needs its markup baked; a property without a setter can't be set.
bool liveEditable(const TypeInfo &type, const Property &p);

// Sets the property from a scene file's form of the value; "" when set, else why not.
std::string setFromJson(Node &node, const Property &p, const nlohmann::json &value);

} // namespace remote_answers

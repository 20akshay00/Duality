// StoryOutline: what the play-through panel lists about a story, read from inklecate's JSON
// (build/dialogue/NAME.ink.json): its global variables (ink `VAR`) with their kinds, and the
// places it can start from (knots and the named parts inside them, "knot.stitch").
//
// The compiled .bin has neither in a form inkcpp lists: its globals are found by a hash of the
// name, so the names come from here. Plain C++ (no SDL, no ImGui), tested in tests/editor/project/.

#pragma once

#include <optional>
#include <string>
#include <vector>

struct StoryVariable
{
    enum class Kind
    {
        Int,
        Bool,
        String,
        Other, // a float, a list or a divert target: shown, not read (LoadedStory has no getter)
    };
    std::string name;
    Kind kind = Kind::Other;
};

struct StoryOutline
{
    std::vector<StoryVariable> variables; // in the order the story declares them
    std::vector<std::string> knots;       // "tower", "tower.stairs", in the story's order
};

// The outline of the story in `json`; nullopt (and `error`) if it isn't inklecate's output.
std::optional<StoryOutline> readStoryOutline(const std::string &json, std::string &error);

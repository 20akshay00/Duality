#include "editor/project/stories/story_outline.h"

#include "third_party/nlohmann/json.hpp"

namespace {

using json = nlohmann::ordered_json; // keeps the story's order

// The named containers of a container: ink's JSON puts them in an object as its last element.
const json *namedContents(const json &container)
{
    if (!container.is_array() || container.empty() || !container.back().is_object())
        return nullptr;
    return &container.back();
}

// Names inklecate makes up for choices ("c-0"), gathers ("g-0") and its own temporaries ("$r1"),
// and the object's flag entries ("#f", "#n"): not places a writer named.
bool isWriterName(const std::string &name)
{
    if (name.empty() || name[0] == '$' || name[0] == '#' || name == "global decl")
        return false;
    if (name.size() > 2 && (name[0] == 'c' || name[0] == 'g') && name[1] == '-' &&
        name.find_first_not_of("0123456789", 2) == std::string::npos)
        return false;
    return true;
}

// "global decl" is a list of instructions: each value pushed, then {"VAR=": "name"}. A string is
// "str", "^text", "/str"; a number, a bool, a list or a divert target is one element.
void readVariables(const json &decl, std::vector<StoryVariable> &out)
{
    StoryVariable::Kind pending = StoryVariable::Kind::Other;
    for (const json &item : decl)
    {
        if (item.is_object() && item.contains("VAR="))
        {
            out.push_back({item["VAR="].get<std::string>(), pending});
            pending = StoryVariable::Kind::Other;
        }
        else if (item.is_boolean())
            pending = StoryVariable::Kind::Bool;
        else if (item.is_number_integer())
            pending = StoryVariable::Kind::Int;
        else if (item.is_number_float() || item.is_object())
            pending = StoryVariable::Kind::Other;
        else if (item == "str")
            pending = StoryVariable::Kind::String;
    }
}

} // namespace

std::optional<StoryOutline> readStoryOutline(const std::string &text, std::string &error)
{
    json story = json::parse(text, nullptr, false);
    if (story.is_discarded() || !story.is_object() || !story.contains("root"))
    {
        error = "not a compiled ink story (inklecate's JSON)";
        return std::nullopt;
    }
    StoryOutline outline;
    const json *top = namedContents(story["root"]);
    if (!top)
        return outline;
    for (const auto &[name, container] : top->items())
    {
        if (name == "global decl")
            readVariables(container, outline.variables);
        if (!isWriterName(name))
            continue;
        outline.knots.push_back(name);
        if (const json *inner = namedContents(container))
            for (const auto &[innerName, innerContainer] : inner->items())
                if (isWriterName(innerName) && innerContainer.is_array())
                    outline.knots.push_back(name + "." + innerName);
    }
    return outline;
}

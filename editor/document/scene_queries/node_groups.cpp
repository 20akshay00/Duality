#include "editor/document/scene_queries/node_groups.h"

#include <algorithm>

namespace {

std::vector<std::string> groupsOf(const OrderedJson &entry)
{
    std::vector<std::string> out;
    if (entry.is_object() && entry.contains("groups") && entry["groups"].is_array())
        for (const OrderedJson &g : entry["groups"])
            if (g.is_string() && std::find(out.begin(), out.end(), g.get<std::string>()) == out.end())
                out.push_back(g.get<std::string>());
    return out;
}

// The groups the scene `name` gives its root, its own instance's first. `depth` stops a scene that
// contains itself (the converter reports it).
std::vector<std::string> rootGroups(const std::string &name, const SceneTextSource &sources, int depth)
{
    std::optional<std::string> text = sources && depth < 8 ? sources(name) : std::nullopt;
    if (!text)
        return {};
    const OrderedJson doc = OrderedJson::parse(*text, nullptr, false, /*ignore_comments=*/true);
    if (!doc.is_object() || !doc.contains("nodes") || !doc["nodes"].is_array() || doc["nodes"].empty())
        return {};
    const OrderedJson &root = doc["nodes"][0];
    std::vector<std::string> out;
    if (root.is_object() && root.contains("instance") && root["instance"].is_string())
        out = rootGroups(root["instance"], sources, depth + 1);
    for (const std::string &g : groupsOf(root))
        if (std::find(out.begin(), out.end(), g) == out.end())
            out.push_back(g);
    return out;
}

} // namespace

namespace node_groups {

std::vector<std::string> own(const SceneFile &file, int node) { return groupsOf(file.nodes[size_t(node)].value); }

std::vector<std::string> fromInstance(const SceneFile &file, int node, const SceneTextSource &sources)
{
    const OrderedJson &entry = file.nodes[size_t(node)].value;
    if (!entry.contains("instance") || !entry["instance"].is_string())
        return {};
    return rootGroups(entry["instance"], sources, 0);
}

std::vector<SceneGroup> inScene(const SceneFile &file)
{
    std::vector<SceneGroup> out;
    for (const auto &node : file.nodes)
        for (const std::string &g : groupsOf(node.value))
        {
            auto it = std::find_if(out.begin(), out.end(), [&](const SceneGroup &s) { return s.name == g; });
            if (it == out.end())
                out.push_back({g, 1});
            else
                it->nodes++;
        }
    std::sort(out.begin(), out.end(), [](const SceneGroup &a, const SceneGroup &b) { return a.name < b.name; });
    return out;
}

std::string problem(const std::string &name)
{
    if (name.empty())
        return "A group needs a name.";
    if (name.find_first_not_of(' ') == std::string::npos || name.front() == ' ' || name.back() == ' ')
        return "A group name can't start or end with a space.";
    return "";
}

} // namespace node_groups

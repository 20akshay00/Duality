#include "editor/document/scene_queries/node_values.h"

#include "editor/document/scene_queries/kept_scene_files.h"
#include "editor/document/scene_queries/scene_paths.h"

namespace {

constexpr int MAX_DEPTH = 8;

void overlay(OrderedJson &onto, const OrderedJson &values)
{
    if (values.is_object())
        for (auto it = values.begin(); it != values.end(); ++it)
            onto[it.key()] = it.value();
}

NodeValues resolve(const SceneFile &file, int node, const std::string &inner, const SceneTextSource &sources, int depth)
{
    NodeValues out;
    if (node < 0 || node >= int(file.nodes.size()) || depth > MAX_DEPTH)
        return out;
    const OrderedJson &entry = file.nodes[size_t(node)].value;
    const std::string instance = entry.contains("instance") && entry["instance"].is_string() ? entry["instance"].get<std::string>() : "";

    if (inner.empty())
    {
        if (entry.contains("props"))
            overlay(out.own, entry["props"]);
        if (instance.empty())
        {
            out.type = entry.value("type", std::string());
            return out;
        }
    }
    else if (entry.contains("overrides") && entry["overrides"].contains(inner))
        overlay(out.own, entry["overrides"][inner]);
    if (instance.empty())
        return out; // a path inside something that isn't an instance

    // The instanced scene: its root (for the instance itself) or the node at `inner`.
    out.instanceOf = instance;
    const std::optional<std::string> text = sources(instance);
    const std::shared_ptr<const SceneFile> scene = text ? keptSceneFile(instance, *text) : nullptr;
    if (!scene)
        return out;
    std::string rest;
    const int there = inner.empty() ? 0 : scene_paths::owner(*scene, inner, rest);
    const NodeValues base = resolve(*scene, there, rest, sources, depth + 1);
    out.type = inner.empty() && entry.contains("type") && entry["type"].is_string() ? entry["type"].get<std::string>()
                                                                                    : base.type; // a script on the instance
    overlay(out.inherited, base.inherited);
    overlay(out.inherited, base.own);
    return out;
}

} // namespace

NodeValues resolveNodeValues(const SceneFile &file, int node, const std::string &inner, const SceneTextSource &sources)
{
    return resolve(file, node, inner, sources, 0);
}

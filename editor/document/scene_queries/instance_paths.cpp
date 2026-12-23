#include "editor/document/scene_queries/instance_paths.h"

#include "editor/document/scene_queries/kept_scene_files.h"

namespace {

constexpr int MAX_DEPTH = 8;

std::string text(const OrderedJson &node, const char *key)
{
    return node.contains(key) && node[key].is_string() ? node[key].get<std::string>() : "";
}

// The nodes of `file`, placed under `prefix` ("" or "a/b/"); its root is the instance node itself.
void collect(const SceneFile &file, const std::string &prefix, const SceneTextSource &sources, int depth,
             std::set<std::string> &out)
{
    for (size_t i = 0; i < file.nodes.size(); i++)
    {
        const OrderedJson &n = file.nodes[i].value;
        const std::string instance = text(n, "instance");
        if (instance.empty())
            continue;
        std::string path;
        if (i > 0)
        {
            const std::string parent = n.contains("parent") ? text(n, "parent") : ".";
            path = parent == "." ? text(n, "name") : parent + "/" + text(n, "name");
        }
        // The root of an inner file (i == 0) is the instance node already counted; an
        // instance as the outer root (an inherited scene) isn't one to select through.
        if (i > 0)
            out.insert(prefix + path);
        if (depth >= MAX_DEPTH)
            continue;
        const std::optional<std::string> source = sources(instance);
        if (const std::shared_ptr<const SceneFile> inner = source ? keptSceneFile(instance, *source) : nullptr)
        {
            std::string innerPrefix = prefix;
            if (i > 0)
                innerPrefix += path + "/";
            collect(*inner, innerPrefix, sources, depth + 1, out);
        }
    }
}

} // namespace

std::set<std::string> instanceRootPaths(const SceneFile &file, const SceneTextSource &sources)
{
    std::set<std::string> out;
    collect(file, "", sources, 0, out);
    return out;
}

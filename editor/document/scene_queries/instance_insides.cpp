#include "editor/document/scene_queries/instance_insides.h"

#include "editor/document/scene_queries/kept_scene_files.h"
#include "editor/document/scene_queries/scene_paths.h"

namespace {

constexpr int MAX_DEPTH = 8;

std::string text(const OrderedJson &node, const char *key)
{
    return node.contains(key) && node[key].is_string() ? node[key].get<std::string>() : "";
}

std::vector<InstanceInside> insidesOf(const std::string &sceneName, const std::string &prefix,
                                      const SceneTextSource &sources, int depth);

// Node `node`'s children in `file`, each under `prefix` ("" or "objects/coin1/").
std::vector<InstanceInside> childrenOf(const SceneFile &file, int node, const std::string &prefix,
                                       const SceneTextSource &sources, int depth)
{
    std::vector<InstanceInside> out;
    for (int child : scene_paths::children(file, node))
    {
        const OrderedJson &n = file.nodes[size_t(child)].value;
        InstanceInside inside;
        inside.name = scene_paths::nameOf(file, child);
        inside.path = prefix + scene_paths::pathOf(file, child);
        inside.instanceOf = text(n, "instance");
        inside.type = inside.instanceOf.empty() ? text(n, "type") : "instance: " + inside.instanceOf;
        if (!inside.instanceOf.empty())
            inside.children = insidesOf(inside.instanceOf, inside.path + "/", sources, depth + 1);
        // This file's children of an instance come after its scene's own.
        for (InstanceInside &c : childrenOf(file, child, prefix, sources, depth))
            inside.children.push_back(std::move(c));
        out.push_back(std::move(inside));
    }
    return out;
}

std::vector<InstanceInside> insidesOf(const std::string &sceneName, const std::string &prefix,
                                      const SceneTextSource &sources, int depth)
{
    if (depth > MAX_DEPTH)
        return {};
    const std::optional<std::string> source = sources(sceneName);
    const std::shared_ptr<const SceneFile> file = source ? keptSceneFile(sceneName, *source) : nullptr;
    if (!file || file->nodes.empty())
        return {};
    return childrenOf(*file, 0, prefix, sources, depth);
}

} // namespace

std::vector<InstanceInside> instanceInsides(const std::string &sceneName, const SceneTextSource &sources)
{
    return insidesOf(sceneName, "", sources, 0);
}

std::vector<std::string> insideChildNames(const std::vector<InstanceInside> &insides, const std::string &inner)
{
    const std::vector<InstanceInside> *level = &insides;
    if (!inner.empty())
    {
        const InstanceInside *at = findInside(insides, inner);
        if (!at)
            return {};
        level = &at->children;
    }
    std::vector<std::string> out;
    for (const InstanceInside &i : *level)
        out.push_back(i.name);
    return out;
}

const InstanceInside *findInside(const std::vector<InstanceInside> &insides, const std::string &path)
{
    for (const InstanceInside &i : insides)
    {
        if (i.path == path)
            return &i;
        if (path.size() > i.path.size() && path.compare(0, i.path.size(), i.path) == 0 && path[i.path.size()] == '/')
            return findInside(i.children, path);
    }
    return nullptr;
}

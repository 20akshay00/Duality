#include "editor/document/scene_queries/canvas_flags.h"

#include "editor/document/scene_queries/scene_paths.h"

namespace {

// The node, then its ancestors up to the root.
std::vector<int> selfAndAncestors(const SceneFile &file, int node)
{
    std::vector<int> chain;
    if (node < 0 || node >= int(file.nodes.size()))
        return chain;
    chain.push_back(node);
    std::string path = scene_paths::pathOf(file, node);
    while (!path.empty())
    {
        const size_t slash = path.rfind('/');
        path = slash == std::string::npos ? "" : path.substr(0, slash);
        const int up = scene_paths::find(file, path);
        if (up < 0)
            break;
        chain.push_back(up);
    }
    return chain;
}

} // namespace

namespace canvas_flags {

const char *key(CanvasFlag flag) { return flag == CanvasFlag::Locked ? "locked" : "grouped"; }

bool has(const SceneFile &file, int node, CanvasFlag flag)
{
    if (node < 0 || node >= int(file.nodes.size()))
        return false;
    const OrderedJson &entry = file.nodes[size_t(node)].value;
    const auto it = entry.find(key(flag));
    return it != entry.end() && it->is_boolean() && it->get<bool>();
}

bool locked(const SceneFile &file, int node)
{
    for (int n : selfAndAncestors(file, node))
        if (has(file, n, CanvasFlag::Locked))
            return true;
    return false;
}

int groupOf(const SceneFile &file, int node)
{
    int group = node;
    for (int n : selfAndAncestors(file, node)) // inner to outer: the last grouped one is the outermost
        if (has(file, n, CanvasFlag::Grouped))
            group = n;
    return group;
}

} // namespace canvas_flags

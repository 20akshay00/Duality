#include "editor/document/scene_queries/canvas_flags.h"

#include "editor/document/scene_queries/scene_paths.h"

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
    for (int n : scene_paths::selfAndAncestors(file, node))
        if (has(file, n, CanvasFlag::Locked))
            return true;
    return false;
}

int groupOf(const SceneFile &file, int node)
{
    int group = node;
    for (int n : scene_paths::selfAndAncestors(file, node)) // inner to outer: the last grouped one is the outermost
        if (has(file, n, CanvasFlag::Grouped))
            group = n;
    return group;
}

} // namespace canvas_flags

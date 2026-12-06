#include "editor/document/tree_edits/make_scene_root_command.h"

#include "editor/document/scene_queries/scene_paths.h"

#include <algorithm>

void MakeSceneRootCommand::change(SceneFile &file)
{
    const int count = int(file.nodes.size());
    if (node_ <= 0 || node_ >= count)
        return;
    const std::string root = scene_paths::pathOf(file, node_);
    const std::string oldRoot = scene_paths::uniqueChildName(file, node_, scene_paths::nameOf(file, 0));
    // A path ("" the root) in the new tree.
    auto remap = [&](const std::string &q) -> std::string {
        if (q == root)
            return "";
        if (scene_paths::isInside(q, root))
            return q.substr(root.size() + 1);
        return q.empty() ? oldRoot : oldRoot + "/" + q;
    };

    // The new order: the new root and what's under it, then the old root and the rest.
    std::vector<int> order = scene_paths::subtree(file, node_);
    order.push_back(0);
    for (int i = 1; i < count; i++)
        if (std::find(order.begin(), order.end(), i) == order.end())
            order.push_back(i);
    std::vector<SceneFileEntry> nodes;
    for (int i : order)
    {
        SceneFileEntry e = file.nodes[size_t(i)];
        const std::string to = remap(scene_paths::pathOf(file, i));
        if (to.empty())
            e.value.erase("parent");
        else
        {
            const size_t slash = to.rfind('/');
            e.value["name"] = slash == std::string::npos ? to : to.substr(slash + 1);
            e.value["parent"] = slash == std::string::npos ? "." : to.substr(0, slash);
        }
        nodes.push_back(e);
    }
    file.nodes = nodes;
    for (SceneFileEntry &c : file.connections)
        for (const char *key : {"from", "to"})
            if (c.value.contains(key) && c.value[key].is_string())
            {
                const std::string q = c.value[key].get<std::string>();
                const std::string to = remap(q == "." ? "" : q);
                c.value[key] = to.empty() ? "." : to;
            }
    selectAfter_ = 0;
}

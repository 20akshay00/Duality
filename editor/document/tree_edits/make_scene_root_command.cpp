#include "editor/document/tree_edits/make_scene_root_command.h"

#include "editor/document/scene_queries/scene_paths.h"

#include <algorithm>

std::string MakeSceneRootCommand::pathAfter(const std::string &path) const
{
    if (newRoot_.empty())
        return path;
    if (path == newRoot_)
        return "";
    if (scene_paths::isInside(path, newRoot_))
        return path.substr(newRoot_.size() + 1);
    return path.empty() ? oldRoot_ : oldRoot_ + "/" + path;
}

void MakeSceneRootCommand::change(SceneFile &file)
{
    newRoot_.clear();
    const int count = int(file.nodes.size());
    if (node_ <= 0 || node_ >= count)
        return;
    newRoot_ = scene_paths::pathOf(file, node_);
    oldRoot_ = scene_paths::uniqueChildName(file, node_, scene_paths::nameOf(file, 0));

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
        const std::string to = pathAfter(scene_paths::pathOf(file, i));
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
                const std::string to = pathAfter(q == "." ? "" : q);
                c.value[key] = to.empty() ? "." : to;
            }
    selectAfter_ = 0;
}

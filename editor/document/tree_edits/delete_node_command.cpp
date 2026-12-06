#include "editor/document/tree_edits/delete_node_command.h"

#include "editor/document/scene_queries/scene_paths.h"

#include <algorithm>

void DeleteNodeCommand::change(SceneFile &file)
{
    std::vector<std::string> paths;
    std::string parentPath;
    for (int n : scene_paths::outermost(file, nodes_))
        if (n > 0)
        {
            paths.push_back(scene_paths::pathOf(file, n));
            if (parentPath.empty())
                parentPath = file.nodes[size_t(n)].value.value("parent", std::string("."));
        }
    if (paths.empty())
        return;
    name_ = paths.size() == 1 ? scene_paths::nameOf(file, scene_paths::find(file, paths[0]))
                              : std::to_string(paths.size()) + " nodes";
    for (const std::string &p : paths)
        deleteOne(file, scene_paths::find(file, p));
    std::string inner; // a parent inside an instance: the instance is selected
    selectAfter_ = parentPath == "." ? 0 : scene_paths::owner(file, parentPath, inner);
}

void DeleteNodeCommand::deleteOne(SceneFile &file, int node)
{
    if (node <= 0)
        return;
    const std::string path = scene_paths::pathOf(file, node);
    std::vector<int> doomed = scene_paths::subtree(file, node);
    std::sort(doomed.rbegin(), doomed.rend()); // from the back: the others' indices stay valid
    for (int i : doomed)
        file.nodes.erase(file.nodes.begin() + i);
    auto touches = [&](const SceneFileEntry &c) {
        auto inside = [&](const char *key) {
            return c.value.contains(key) && c.value[key].is_string() &&
                   scene_paths::isInside(c.value[key].get<std::string>(), path);
        };
        return inside("from") || inside("to");
    };
    file.connections.erase(std::remove_if(file.connections.begin(), file.connections.end(), touches),
                           file.connections.end());
}

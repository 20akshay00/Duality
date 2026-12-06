#include "editor/document/tree_edits/duplicate_node_command.h"

#include "editor/document/scene_queries/scene_paths.h"

#include <algorithm>

void DuplicateNodeCommand::change(SceneFile &file)
{
    std::vector<std::string> paths;
    for (int n : scene_paths::outermost(file, nodes_))
        if (n > 0) // not the root: a scene has one
            paths.push_back(scene_paths::pathOf(file, n));
    for (const std::string &p : paths)
        selectAfter_ = duplicateOne(file, scene_paths::find(file, p));
    if (paths.size() > 1)
        name_ = std::to_string(paths.size()) + " nodes";
}

int DuplicateNodeCommand::duplicateOne(SceneFile &file, int node)
{
    name_ = scene_paths::nameOf(file, node);
    const std::string from = scene_paths::pathOf(file, node);
    const std::string parentPath = file.nodes[size_t(node)].value.value("parent", std::string("."));
    // (A node added inside an instance has its parent there: the names are this file's at that place.)
    const std::string copyName = scene_paths::uniqueChildNameAt(file, parentPath == "." ? "" : parentPath, name_);
    const std::string to = parentPath == "." ? copyName : parentPath + "/" + copyName;

    // The branch's entries, moved into the copy's path.
    const std::vector<int> branch = scene_paths::subtree(file, node);
    std::vector<SceneFileEntry> copies;
    for (int i : branch)
    {
        SceneFileEntry e = file.nodes[size_t(i)];
        if (i == node)
            e.value["name"] = copyName;
        else
            e.value["parent"] = scene_paths::moved(e.value.value("parent", std::string(".")), from, to);
        copies.push_back(e);
    }
    const int at = *std::max_element(branch.begin(), branch.end()) + 1;
    file.nodes.insert(file.nodes.begin() + at, copies.begin(), copies.end());

    // Connections from inside the branch: the copy gets its own.
    std::vector<SceneFileEntry> connections;
    for (const SceneFileEntry &c : file.connections)
        if (c.value.contains("from") && c.value["from"].is_string() &&
            scene_paths::isInside(c.value["from"].get<std::string>(), from))
        {
            SceneFileEntry copy = c;
            copy.comments.clear();
            copy.value["from"] = scene_paths::moved(c.value["from"].get<std::string>(), from, to);
            if (copy.value.contains("to") && copy.value["to"].is_string())
                copy.value["to"] = scene_paths::moved(copy.value["to"].get<std::string>(), from, to);
            connections.push_back(copy);
        }
    file.connections.insert(file.connections.end(), connections.begin(), connections.end());
    return at;
}

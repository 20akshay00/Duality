#include "editor/document/duplicate_node_command.h"

#include "editor/document/scene_paths.h"

#include <algorithm>

void DuplicateNodeCommand::change(SceneFile &file)
{
    if (node_ <= 0 || node_ >= int(file.nodes.size()))
        return; // not the root: a scene has one
    name_ = scene_paths::nameOf(file, node_);
    const std::string from = scene_paths::pathOf(file, node_);
    const std::string parentPath = file.nodes[size_t(node_)].value.value("parent", std::string("."));
    const int parent = parentPath == "." ? 0 : scene_paths::find(file, parentPath);
    const std::string copyName = scene_paths::uniqueChildName(file, parent, name_);
    const std::string to = parentPath == "." ? copyName : parentPath + "/" + copyName;

    // The branch's entries, moved into the copy's path.
    const std::vector<int> branch = scene_paths::subtree(file, node_);
    std::vector<SceneFileEntry> copies;
    for (int i : branch)
    {
        SceneFileEntry e = file.nodes[size_t(i)];
        if (i == node_)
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
    selectAfter_ = at;
}

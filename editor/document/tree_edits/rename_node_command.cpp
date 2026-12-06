#include "editor/document/tree_edits/rename_node_command.h"

namespace {

// `path` is `from` or inside it: the same path under `to`. Otherwise unchanged.
std::string moved(const std::string &path, const std::string &from, const std::string &to)
{
    if (path == from)
        return to;
    if (path.size() > from.size() && path.compare(0, from.size(), from) == 0 && path[from.size()] == '/')
        return to + path.substr(from.size());
    return path;
}

void moveString(OrderedJson &object, const char *key, const std::string &from, const std::string &to)
{
    if (object.contains(key) && object[key].is_string())
        object[key] = moved(object[key].get<std::string>(), from, to);
}

} // namespace

void RenameNodeCommand::apply(SceneFile &file)
{
    OrderedJson &node = file.nodes[size_t(node_)].value;
    oldName_ = node.value("name", "");
    if (node_ == 0)
    {
        node["name"] = newName_; // the root's name isn't part of any path
        return;
    }
    const std::string parent = node.value("parent", ".");
    oldPath_ = parent == "." ? oldName_ : parent + "/" + oldName_;
    newPath_ = parent == "." ? newName_ : parent + "/" + newName_;
    rename(file, newName_, oldPath_, newPath_);
}

void RenameNodeCommand::revert(SceneFile &file)
{
    if (node_ == 0)
    {
        file.nodes[0].value["name"] = oldName_;
        return;
    }
    rename(file, oldName_, newPath_, oldPath_);
}

void RenameNodeCommand::rename(SceneFile &file, const std::string &to, const std::string &fromPath,
                               const std::string &toPath)
{
    file.nodes[size_t(node_)].value["name"] = to;
    for (size_t i = 1; i < file.nodes.size(); i++)
        if (int(i) != node_)
            moveString(file.nodes[i].value, "parent", fromPath, toPath);
    for (SceneFileEntry &c : file.connections)
    {
        moveString(c.value, "from", fromPath, toPath);
        moveString(c.value, "to", fromPath, toPath);
    }
}

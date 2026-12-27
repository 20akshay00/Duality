// RenameNodeCommand: a new name for a node. Its descendants' "parent" paths and
// the connections naming it or them follow (they are paths from the root).
// NodeRef values follow too, by pathAfter (follow_node_refs_command.h).
// Check SceneDocument::renameProblem before making one.

#pragma once

#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/undo/scene_command.h"

class RenameNodeCommand : public SceneCommand
{
public:
    RenameNodeCommand(int node, std::string newName) : node_(node), newName_(std::move(newName)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return "Rename to " + newName_; }
    bool movesNodes() const override { return true; }
    std::string pathAfter(const std::string &path) const override
    {
        return scene_paths::moved(path, oldPath_, newPath_);
    }

private:
    // Renames node_ to `to`, moving every path under `fromPath` to `toPath`.
    void rename(SceneFile &file, const std::string &to, const std::string &fromPath, const std::string &toPath);

    int node_;
    std::string newName_, oldName_;
    std::string oldPath_, newPath_; // the node's path from the root before and after
};

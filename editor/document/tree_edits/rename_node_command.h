// RenameNodeCommand: a new name for a node. Its descendants' "parent" paths and
// the connections naming it or them follow (they are paths from the root).
// NodeRef properties (relative paths like "../sun") are not rewritten yet.
// Check SceneDocument::renameProblem before making one.

#pragma once

#include "editor/document/undo/scene_command.h"

class RenameNodeCommand : public SceneCommand
{
public:
    RenameNodeCommand(int node, std::string newName) : node_(node), newName_(std::move(newName)) {}

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override { return "Rename to " + newName_; }

private:
    // Renames node_ to `to`, moving every path under `fromPath` to `toPath`.
    void rename(SceneFile &file, const std::string &to, const std::string &fromPath, const std::string &toPath);

    int node_;
    std::string newName_, oldName_;
    std::string oldPath_, newPath_; // the node's path from the root before and after
};

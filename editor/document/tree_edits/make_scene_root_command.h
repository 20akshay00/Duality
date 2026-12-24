// MakeSceneRootCommand: a node becomes the scene's root. Its descendants stay under it; the old
// root becomes its last child (its name made unique there) and keeps its other children, the
// branch the node came from included. "parent" paths, connections and NodeRef values follow (as
// MoveNodeCommand). The new root is selected.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

class MakeSceneRootCommand : public TreeEditCommand
{
public:
    explicit MakeSceneRootCommand(int node) : node_(node) {}
    std::string label() const override { return "Make scene root"; }
    bool movesNodes() const override { return true; }
    std::string pathAfter(const std::string &path) const override;

protected:
    void change(SceneFile &file) override;

private:
    int node_;
    std::string newRoot_; // where the new root was; "" when nothing changed
    std::string oldRoot_; // the old root's name under it
};

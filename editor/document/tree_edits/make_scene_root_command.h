// MakeSceneRootCommand: a node becomes the scene's root. Its descendants stay under it; the old
// root becomes its last child (its name made unique there) and keeps its other children, the
// branch the node came from included. "parent" paths and connections follow; NodeRef property
// values don't yet (as MoveNodeCommand). The new root is selected.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

class MakeSceneRootCommand : public TreeEditCommand
{
public:
    explicit MakeSceneRootCommand(int node) : node_(node) {}
    std::string label() const override { return "Make scene root"; }

protected:
    void change(SceneFile &file) override;

private:
    int node_;
};

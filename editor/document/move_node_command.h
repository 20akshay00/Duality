// MoveNodeCommand: a node (with its descendants) to another parent, or to another
// place among its siblings (`position`: its index among the new parent's children,
// counted without it; -1: last). Paths that name it or anything inside it follow
// (descendants' "parent", connections); NodeRef values don't yet. A name taken by a
// new sibling is made unique. Not the root, and not into itself. The node stays selected.

#pragma once

#include "editor/document/tree_edit_command.h"

class MoveNodeCommand : public TreeEditCommand
{
public:
    MoveNodeCommand(int node, int newParent, int position = -1)
        : node_(node), newParent_(newParent), position_(position) {}
    std::string label() const override { return "Move " + name_; }

protected:
    void change(SceneFile &file) override;

private:
    int node_, newParent_, position_;
    std::string name_ = "node";
};

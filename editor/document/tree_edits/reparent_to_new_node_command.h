// ReparentToNewNodeCommand: a new node takes the place of the first of `nodes` among its
// siblings, and the nodes (the outermost of them, in file order; not the root) move under it,
// with their descendants (MoveNodeCommand's rules: paths and connections follow, names made
// unique). Positions stay as they were, relative to the new node: a new node at the origin
// leaves siblings where they were. The new node is selected.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

class ReparentToNewNodeCommand : public TreeEditCommand
{
public:
    // `node`: the new entry without "parent" ({ "name": "Node2D", "type": "Node2D" }).
    ReparentToNewNodeCommand(std::vector<int> nodes, OrderedJson node) : nodes_(std::move(nodes)), node_(std::move(node)) {}
    std::string label() const override { return "Reparent to new " + node_.value("name", std::string("node")); }

protected:
    void change(SceneFile &file) override;

private:
    std::vector<int> nodes_;
    OrderedJson node_;
};

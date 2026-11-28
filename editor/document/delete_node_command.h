// DeleteNodeCommand: a node, its descendants, and the connections from or to any of
// them. Not the root (a scene always has one). Its parent is selected.

#pragma once

#include "editor/document/tree_edit_command.h"

class DeleteNodeCommand : public TreeEditCommand
{
public:
    explicit DeleteNodeCommand(int node) : nodes_{node} {}
    // Several (their branches; the root is never deleted).
    explicit DeleteNodeCommand(std::vector<int> nodes) : nodes_(std::move(nodes)) {}
    std::string label() const override { return "Delete " + name_; }

protected:
    void change(SceneFile &file) override;

private:
    void deleteOne(SceneFile &file, int node);
    std::vector<int> nodes_;
    std::string name_ = "node";
};

// DuplicateNodeCommand: a copy of a node and its descendants, placed right after it
// under the same parent, named uniquely (coin -> coin2). Connections from inside the
// copied branch are copied too, pointing at the copy. The copy is selected.

#pragma once

#include "editor/document/tree_edit_command.h"

class DuplicateNodeCommand : public TreeEditCommand
{
public:
    explicit DuplicateNodeCommand(int node) : nodes_{node} {}
    // Several (their branches, each after itself; the last copy is selected).
    explicit DuplicateNodeCommand(std::vector<int> nodes) : nodes_(std::move(nodes)) {}
    std::string label() const override { return "Duplicate " + name_; }

protected:
    void change(SceneFile &file) override;

private:
    int duplicateOne(SceneFile &file, int node); // the copy's index
    std::vector<int> nodes_;
    std::string name_ = "node";
};

// MoveNodeCommand: a node (with its descendants) to another parent, or to another
// place among its siblings (`position`: its index among the new parent's children,
// counted without it; -1: last). Paths that name it or anything inside it follow
// (descendants' "parent", connections, and NodeRef values by pathAfter). A name taken by a
// new sibling is made unique. Not the root, and not into itself. The node stays selected.
// `inner` (with `innerNames`) is a place inside the instance `newParent` is, as AddNodeCommand's.

#pragma once

#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/undo/tree_edit_command.h"

#include <string>
#include <vector>

class MoveNodeCommand : public TreeEditCommand
{
public:
    MoveNodeCommand(int node, int newParent, int position = -1, std::string inner = "",
                    std::vector<std::string> innerNames = {})
        : node_(node), newParent_(newParent), position_(position), inner_(std::move(inner)),
          innerNames_(std::move(innerNames))
    {
    }
    std::string label() const override { return "Move " + name_; }
    bool movesNodes() const override { return true; }
    std::string pathAfter(const std::string &path) const override { return scene_paths::moved(path, from_, to_); }

protected:
    void change(SceneFile &file) override;

private:
    int node_, newParent_, position_;
    std::string inner_;
    std::vector<std::string> innerNames_;
    std::string name_ = "node";
    std::string from_, to_; // the node's path before and after; both "" when nothing moved
};

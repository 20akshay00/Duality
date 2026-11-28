// NodeClipboard: Copy, Cut and Paste of nodes (docs/editor-plan.md, v1). A copied node and
// its descendants go to the system clipboard as JSON, so they paste into another scene
// too:
//
//     { "dualityNodes": 1,
//       "nodes": [ { "name": "Coin", "type": "Area2D", ... },             the copied node: no parent
//                  { "name": "Sprite", "type": "Sprite2D", "parent": "." } its children: paths from it
//                ],
//       "connections": [ { "from": ".", "signal": ..., "to": "Sprite", ... } ] }
//
// Only connections inside the branch (both ends) come along; ones to the rest of the
// scene wouldn't mean anything elsewhere. PasteNodesCommand puts a branch under a node.

#pragma once

#include "editor/document/tree_edit_command.h"

#include <optional>
#include <string>
#include <vector>

struct NodeBranch
{
    std::vector<SceneFileEntry> nodes; // [0] the branch's root (no "parent"); the rest relative to it
    std::vector<SceneFileEntry> connections;
};

// Node `node` of `file` and its descendants, as clipboard text.
std::string copyNodeBranch(const SceneFile &file, int node);
// Several nodes' branches (one inside another counts once).
std::string copyNodeBranches(const SceneFile &file, const std::vector<int> &nodes);
// Clipboard text as branches; empty if it isn't any.
std::vector<NodeBranch> readNodeBranches(const std::string &text);
// The first of them; nullopt if none.
std::optional<NodeBranch> readNodeBranch(const std::string &text);

// Pastes a branch as the last child of node `parent`, named uniquely ("Coin" -> "Coin2").
// The pasted node is selected.
class PasteNodesCommand : public TreeEditCommand
{
public:
    PasteNodesCommand(int parent, NodeBranch branch) : parent_(parent), branches_{std::move(branch)} {}
    PasteNodesCommand(int parent, std::vector<NodeBranch> branches) : parent_(parent), branches_(std::move(branches)) {}
    std::string label() const override { return "Paste " + name_; }

protected:
    void change(SceneFile &file) override;

private:
    int parent_;
    int pasteOne(SceneFile &file, const NodeBranch &branch); // its index
    std::vector<NodeBranch> branches_;
    std::string name_ = "nodes";
};

// SceneCommand: one reversible edit to a scene's data, the unit of undo
// (docs/editor-plan.md, sections 2.3 and 7.3). Panels and the canvas never change
// a SceneFile directly: they make a command and hand it to the SceneDocument,
// which applies it and keeps it in the undo history.
//
// apply() is called once when the command is executed and again on every redo;
// revert() undoes exactly what apply() did. Both receive the same file the
// command was made for, in the state it left it (the history guarantees the order).

#pragma once

#include "duality/asset_pipeline/scenes/scene_file.h"

#include <string>

class SceneCommand
{
public:
    virtual ~SceneCommand() = default;
    virtual void apply(SceneFile &file) = 0;
    virtual void revert(SceneFile &file) = 0;
    virtual std::string label() const = 0; // for menus: "Undo Set position"
    // The node to select once applied (a new or moved node), -1: leave the selection.
    virtual int selectAfter() const { return -1; }

    // For commands that move or rename nodes: whether this is one, and, once applied, where the node
    // that was at `path` (from the root, "" the root) is now. NodeRef values follow by it
    // (tree_edits/follow_node_refs_command.h).
    virtual bool movesNodes() const { return false; }
    virtual std::string pathAfter(const std::string &path) const { return path; }
};

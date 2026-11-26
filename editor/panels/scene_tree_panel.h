// SceneTreePanel: the active scene's nodes as a tree (docs/editor-plan.md, section
// 5.2). Click selects; F2 or a double-click renames (Enter commits, Esc cancels),
// through a RenameNodeCommand. A right-click opens the node's menu: the app's node
// commands (add a child, instance a scene, duplicate, delete), with their shortcuts.
//
// Drag a node onto another to move it: onto the upper quarter of a row, it goes before
// that node; onto the lower quarter, after it; onto the middle, it becomes its last
// child (a MoveNodeCommand).

#pragma once

#include "editor/app/app_command_list.h"
#include "editor/app/output_log.h"
#include "editor/document/scene_document.h"

#include <string>

class SceneTreePanel
{
public:
    void draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands);

private:
    void drawNode(SceneDocument &doc, int index, OutputLog &log, AppCommandList &commands);
    void dropTarget(SceneDocument &doc, int index);

    const SceneDocument *renamingIn_ = nullptr;
    int renaming_ = -1;      // the node being renamed, or -1
    std::string newName_;
    bool focusField_ = false;

    // A drop, done once the tree is drawn (the list mustn't change while it is).
    struct Move
    {
        int node = -1, parent = -1, position = -1;
    } pendingMove_;
};

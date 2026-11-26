// SceneTreePanel: the active scene's nodes as a tree (docs/editor-plan.md, section
// 5.2). Click selects; F2 or a double-click renames (Enter commits, Esc cancels),
// through a RenameNodeCommand. Adding, deleting and moving nodes come in step 3d.

#pragma once

#include "editor/app/output_log.h"
#include "editor/document/scene_document.h"

#include <string>

class SceneTreePanel
{
public:
    void draw(SceneDocument *doc, OutputLog &log);

private:
    void drawNode(SceneDocument &doc, int index, OutputLog &log);

    const SceneDocument *renamingIn_ = nullptr;
    int renaming_ = -1;      // the node being renamed, or -1
    std::string newName_;
    bool focusField_ = false;
};

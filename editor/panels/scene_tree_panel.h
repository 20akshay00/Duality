// SceneTreePanel: the active scene's nodes as a tree (docs/editor-plan.md, section
// 5.2). Click selects; F2 or a double-click renames (Enter commits, Esc cancels),
// through a RenameNodeCommand. A right-click opens the node's menu: the app's node
// commands (add a child, instance a scene, duplicate, delete), with their shortcuts.
//
// Drag a node onto another to move it: onto the upper quarter of a row, it goes before
// that node; onto the lower quarter, after it; onto the middle, it becomes its last
// child (a MoveNodeCommand).
//
// An instance's insides (instance_insides.h) are listed under it, greyed, folded at
// first: clicking one selects it as a click on the canvas would, for the inspector to
// edit as overrides. They can't be renamed, moved or deleted here: that is their own
// scene's to change, which the button at the end of an instance's row (or its menu)
// opens. A selection made on the canvas unfolds the rows above it.

#pragma once

#include "editor/app/app_command_list.h"
#include "editor/app/output_log.h"
#include "editor/document/instance_insides.h"
#include "editor/document/scene_document.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class SceneTreePanel
{
public:
    // `openable`: the scenes that have a file to open (maps' scenes don't).
    // Returns the name of a scene to open, or "".
    std::string draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands, const SceneTextSource &sources,
                     const std::vector<std::string> &openable);

private:
    void drawNode(SceneDocument &doc, int index, OutputLog &log, AppCommandList &commands);
    void drawInside(SceneDocument &doc, int owner, const InstanceInside &inside);
    void dropTarget(SceneDocument &doc, int index);
    // A button at the row's right end that opens scene `name`; true if clicked.
    bool openButton(const std::string &name);
    void openMenuItem(const std::string &name);
    bool canOpen(const std::string &name) const;
    void startRename(SceneDocument &doc, int index);
    const std::vector<InstanceInside> &insidesOf(const std::string &sceneName);

    const SceneDocument *renamingIn_ = nullptr;
    int renaming_ = -1;      // the node being renamed, or -1
    std::string newName_;
    bool focusField_ = false;

    // A drop, done once the tree is drawn (the list mustn't change while it is).
    struct Move
    {
        int node = -1, parent = -1, position = -1;
    } pendingMove_;

    // Instances' insides by scene name, read again when the scene changes.
    const SceneDocument *insidesDoc_ = nullptr;
    uint64_t insidesRevision_ = 0;
    std::map<std::string, std::vector<InstanceInside>> insides_;
    const SceneTextSource *sources_ = nullptr;
    const std::vector<std::string> *openable_ = nullptr;

    // The selection last drawn: a new one unfolds the rows above it (once).
    const SceneDocument *shownDoc_ = nullptr;
    int shownNode_ = -1;
    std::string shownInner_;
    std::string reveal_; // the path to unfold to, from the root; "" for none
    bool revealing_ = false;

    std::string toOpen_;
};

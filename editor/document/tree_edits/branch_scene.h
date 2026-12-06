// Branches and scenes (docs/editor-plan.md, v1), as Godot's:
//
//   Save branch as scene   a node and its descendants become a scene file of their own,
//                          and the node becomes an instance of it. Connections inside the
//                          branch go with it; ones from the rest of the scene to the node
//                          itself stay (the instance has its path); ones to the nodes inside
//                          it are dropped (counted, for the log).
//   Make local             an instance becomes the nodes of its scene, here: the scene's
//                          root takes the instance's name and place, with the instance's
//                          props over the root's, each inner node gets its overrides, and
//                          the scene's connections come along.
//
// The new scene file is the app's to write (branchSceneText); undoing the command keeps it.

#pragma once

#include "editor/document/undo/tree_edit_command.h"

#include <string>

// The scene file text a branch makes (its root without a parent).
std::string branchSceneText(const SceneFile &file, int node);

class SaveBranchAsSceneCommand : public TreeEditCommand
{
public:
    SaveBranchAsSceneCommand(int node, std::string sceneName) : node_(node), scene_(std::move(sceneName)) {}
    std::string label() const override { return "Save branch as " + scene_; }
    int droppedConnections() const { return dropped_; }

protected:
    void change(SceneFile &file) override;

private:
    int node_;
    std::string scene_;
    int dropped_ = 0;
};

class MakeLocalCommand : public TreeEditCommand
{
public:
    // `sceneText`: the instanced scene's file.
    MakeLocalCommand(int node, std::string sceneText) : node_(node), sceneText_(std::move(sceneText)) {}
    std::string label() const override { return "Make local"; }

protected:
    void change(SceneFile &file) override;

private:
    int node_;
    std::string sceneText_;
};

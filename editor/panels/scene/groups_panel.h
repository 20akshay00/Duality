// GroupsPanel: the groups of the selected nodes, a tab beside the Inspector and Signals, as
// Godot's Node dock:
//
//   Wall  Node2D
//   From its scene                   groups an instance's scene gives it (change them there)
//     burnable
//   In this scene                    every group a node of this scene file is in
//     [x] solid             2 nodes
//     [ ] door              1 node
//   [group name, like burnable] [Add]
//
// A box is ticked when every selected node is in the group; clicking it puts them all in or takes
// them all out. Each change is a SetGroupMembershipCommand, so it undoes. The model is
// editor/document/scene_queries/node_groups.h.

#pragma once

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_paths.h"

#include <string>

class GroupsPanel
{
public:
    static constexpr const char *WINDOW_ID = "Groups";

    void draw(SceneDocument *doc, const SceneTextSource &sources);

private:
    std::string newGroup_; // the add field's text
};

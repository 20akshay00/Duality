// SignalsPanel: the selected node's signals and their connections (docs/editor-plan.md,
// section 5.7), a tab beside the Inspector, as Godot's Node dock:
//
//   areaEntered(Area2D&)                      [+]   each signal of the node's type and bases
//     -> . :: onTouch                     [code][x] its connections in this scene file
//   Incoming                                        connections that call this node's methods
//     Hit . areaEntered -> onTouch
//
// Connect (+) asks for the target node (any node of this scene) and a method of its type
// whose arguments are the signal's; or a new method's name, with a stub to paste into the
// class (the editor doesn't edit source files: editor-plan.md, 5.7). Disconnect (x) and
// Connect are commands, so they undo. "code" opens the target class's file.
//
// The model is editor/project/node_types/signal_connections.h.

#pragma once

#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/instance_paths.h"
#include "editor/project/node_types/type_catalog.h"

#include <optional>
#include <string>

// A source file to open at a line (the target class of a connection).
struct SignalsPanelOpen
{
    std::string file; // as the catalog has it (a game's relative to its folder)
    int line = 1;
};

class SignalsPanel
{
public:
    static constexpr const char *WINDOW_ID = "Signals";

    std::optional<SignalsPanelOpen> draw(SceneDocument *doc, const TypeCatalog &catalog, const SceneTextSource &sources);

private:
    void drawConnectDialog(SceneDocument &doc, const TypeCatalog &catalog, const SceneTextSource &sources);

    // The connect dialog's state: the signal being connected, from which node.
    bool connectOpening_ = false;
    std::string fromPath_, signal_, signalArgs_;
    int target_ = -1;          // the target node (an index of the file)
    std::string method_;       // chosen or typed
    std::optional<SignalsPanelOpen> open_;
};

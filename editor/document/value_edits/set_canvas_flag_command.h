// SetCanvasFlagCommand: locks or unlocks, groups or ungroups nodes (editor/document/scene_queries/canvas_flags.h).
// Saved as "locked": true / "grouped": true on each node's entry; off is no key.

#pragma once

#include "editor/document/scene_queries/canvas_flags.h"
#include "editor/document/undo/scene_command.h"

#include <vector>

class SetCanvasFlagCommand : public SceneCommand
{
public:
    SetCanvasFlagCommand(std::vector<int> nodes, CanvasFlag flag, bool on)
        : nodes_(std::move(nodes)), flag_(flag), on_(on)
    {
    }

    void apply(SceneFile &file) override;
    void revert(SceneFile &file) override;
    std::string label() const override;

private:
    std::vector<int> nodes_;
    CanvasFlag flag_;
    bool on_;
    std::vector<OrderedJson> before_; // each node's object before
};

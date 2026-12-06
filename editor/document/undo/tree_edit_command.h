// TreeEditCommand: the base of commands that change the scene's tree (add, delete,
// duplicate, move a node): change() edits the node list and connections freely, and
// revert puts back both lists exactly as they were (a snapshot: scenes are small).
// After applying, selectAfter() is the node to select (-1: leave the selection).

#pragma once

#include "editor/document/undo/scene_command.h"

#include <vector>

class TreeEditCommand : public SceneCommand
{
public:
    void apply(SceneFile &file) final
    {
        nodesBefore_ = file.nodes;
        connectionsBefore_ = file.connections;
        selectAfter_ = -1;
        change(file);
    }
    void revert(SceneFile &file) final
    {
        file.nodes = nodesBefore_;
        file.connections = connectionsBefore_;
    }
    int selectAfter() const override { return selectAfter_; }

protected:
    virtual void change(SceneFile &file) = 0;
    int selectAfter_ = -1;

private:
    std::vector<SceneFileEntry> nodesBefore_, connectionsBefore_;
};

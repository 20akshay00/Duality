#include "editor/document/undo/undo_history.h"

void UndoHistory::push(std::unique_ptr<SceneCommand> command)
{
    if (saved_ > next_)
        savedReachable_ = false; // the saved state was among the undone commands, now dropped
    commands_.resize(next_);
    commands_.push_back(std::move(command));
    next_++;
}

bool UndoHistory::undo(SceneFile &file)
{
    if (!canUndo())
        return false;
    commands_[--next_]->revert(file);
    return true;
}

bool UndoHistory::redo(SceneFile &file)
{
    if (!canRedo())
        return false;
    commands_[next_++]->apply(file);
    return true;
}

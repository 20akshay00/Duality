// UndoHistory: the commands applied to one scene, in order, and where in that
// list the scene is now. Undo steps back, redo forward; a new command after an
// undo drops the commands that were undone. Saving marks a point in the list: the
// scene is unsaved ("dirty") whenever it is anywhere else. Saving doesn't clear
// the history (docs/editor-plan.md, section 2.3).

#pragma once

#include "editor/document/undo/scene_command.h"

#include <cstddef>
#include <memory>
#include <vector>

class UndoHistory
{
public:
    // `command` has already been applied.
    void push(std::unique_ptr<SceneCommand> command);

    bool canUndo() const { return next_ > 0; }
    bool canRedo() const { return next_ < commands_.size(); }
    // The command undo / redo would act on (nullptr if none): for "Undo Set position".
    const SceneCommand *nextUndo() const { return canUndo() ? commands_[next_ - 1].get() : nullptr; }
    const SceneCommand *nextRedo() const { return canRedo() ? commands_[next_].get() : nullptr; }

    bool undo(SceneFile &file);
    bool redo(SceneFile &file);

    void markSaved() { saved_ = next_; savedReachable_ = true; }
    bool isAtSave() const { return savedReachable_ && saved_ == next_; }

private:
    std::vector<std::unique_ptr<SceneCommand>> commands_;
    size_t next_ = 0;            // commands_[0, next_) are applied
    size_t saved_ = 0;           // next_ when last saved (or loaded)
    bool savedReachable_ = true; // false once the saved state's commands were dropped
};

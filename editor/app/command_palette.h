// CommandPalette: every command, searchable (Ctrl+Shift+P; docs/editor-plan.md,
// section 2.1). Typing filters at once (each word must appear, in any order),
// arrows move, Enter runs, Esc closes.

#pragma once

#include "editor/widgets/app_command_list.h"

#include <string>

class CommandPalette
{
public:
    void open() { opening_ = true; }
    void draw(const AppCommandList &commands);

private:
    bool opening_ = false;
    std::string filter_;
    int highlighted_ = 0;
    // The command chosen, run at the start of the next frame: a dialog it opens would
    // otherwise see the same Enter press and take its first choice at once.
    const AppCommand *chosen_ = nullptr;
};

// CommandPalette: every command, searchable (Ctrl+Shift+P; docs/editor-plan.md,
// section 2.1). Typing filters at once (each word must appear, in any order),
// arrows move, Enter runs, Esc closes.

#pragma once

#include "editor/app/app_command_list.h"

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
};

// QuickOpenDialog: open a scene or a source file by typing part of its name (Ctrl+Shift+O,
// as in Godot). Every word typed must appear in the name or path, in any order. Up / Down
// move, Enter opens: a scene in the editor, a source file in the code editor (at its first
// line). Esc closes.

#pragma once

#include <optional>
#include <string>
#include <vector>

struct QuickOpenEntry
{
    std::string name; // "walker", "platformer.cpp"
    std::string path; // a scene's name, or a source file's path from the project folder
    bool script = false;
};

class QuickOpenDialog
{
public:
    void open(std::vector<QuickOpenEntry> entries);
    // The entry chosen (the dialog has closed then).
    std::optional<QuickOpenEntry> draw();

private:
    bool opening_ = false;
    std::vector<QuickOpenEntry> entries_;
    std::string filter_;
    int highlighted_ = 0;
};

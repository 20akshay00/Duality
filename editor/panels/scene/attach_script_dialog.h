// AttachScriptDialog: make a C++ class for the selected node and give the node its
// type (docs/editor-plan.md, section 5.4). Asks for the class name (default: the
// node's name in PascalCase), its base (default: the node's type) and the folder
// (default: source), says which files it will write, and why it can't when it can't.
// Enter creates, Esc closes. The app writes the files (script_template.h).

#pragma once

#include <functional>
#include <optional>
#include <string>

struct AttachScriptChoice
{
    std::string className, base, folder;
};

class AttachScriptDialog
{
public:
    void open(AttachScriptChoice defaults);
    // `problem`: why a choice can't be made ("" if it can). Returns the choice made (the
    // dialog has closed then).
    std::optional<AttachScriptChoice> draw(const std::function<std::string(const AttachScriptChoice &)> &problem);

private:
    bool opening_ = false;
    AttachScriptChoice choice_;
};

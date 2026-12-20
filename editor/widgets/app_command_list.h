// AppCommandList: everything the editor can do as a named command with an optional
// shortcut (docs/editor-plan.md, section 2.1). Menus, the command palette and the
// shortcuts all run the same commands, so a menu shows the same shortcut the key does.
//
// Shortcut scopes:
//   Global      works in every panel; `overText` also inside a text field (Ctrl+S)
//   Panel       a panel's own keys (F2 in the tree): not here, the panel asks ImGui
//               for them, and ImGui gives them only to the focused panel
//   Text        a text field's own keys (Ctrl+Z inside a field undoes the typing)

#pragma once

#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

struct AppCommand
{
    std::string id;       // "file.save"
    std::string label;    // "Save scene"
    ImGuiKeyChord shortcut = ImGuiKey_None;
    bool overText = false; // the shortcut also works while typing in a text field
    std::function<void()> run;
    std::function<bool()> enabled; // empty: always
    bool isEnabled() const { return !enabled || enabled(); }
};

class AppCommandList
{
public:
    void add(AppCommand command) { commands_.push_back(std::move(command)); }
    const std::vector<AppCommand> &all() const { return commands_; }
    const AppCommand *find(const std::string &id) const;

    // Runs the command whose global shortcut was pressed this frame (call once per frame).
    void handleShortcuts();
    // A menu item for a command: its label (or `shortLabel`, where a submenu already says the rest),
    // shortcut and enabled state.
    void menuItem(const std::string &id, const std::string &shortLabel = "");
    // Runs a command by id if enabled.
    void run(const std::string &id);

    static std::string shortcutText(ImGuiKeyChord chord);

private:
    std::vector<AppCommand> commands_;
};

#include "editor/widgets/app_command_list.h"

#include "imgui_internal.h" // GetKeyChordName

const AppCommand *AppCommandList::find(const std::string &id) const
{
    for (const AppCommand &c : commands_)
        if (c.id == id)
            return &c;
    return nullptr;
}

void AppCommandList::handleShortcuts()
{
    for (const AppCommand &c : commands_)
    {
        if (c.shortcut == ImGuiKey_None)
            continue;
        // Global: any panel. Over the active item too for the few that must work while
        // typing (saving); the rest leave a text field its own keys (Ctrl+Z, Ctrl+A).
        ImGuiInputFlags flags = ImGuiInputFlags_RouteGlobal;
        if (c.overText)
            flags |= ImGuiInputFlags_RouteOverActive;
        if (ImGui::Shortcut(c.shortcut, flags) && c.isEnabled())
        {
            c.run();
            return; // one command per frame: a command may change the list's state
        }
    }
}

void AppCommandList::menuItem(const std::string &id, const std::string &shortLabel)
{
    const AppCommand *c = find(id);
    if (!c)
        return;
    const std::string keys = shortcutText(c->shortcut);
    const std::string &label = shortLabel.empty() ? c->label : shortLabel;
    if (ImGui::MenuItem(label.c_str(), keys.empty() ? nullptr : keys.c_str(), false, c->isEnabled()))
        c->run();
}

void AppCommandList::run(const std::string &id)
{
    const AppCommand *c = find(id);
    if (c && c->isEnabled())
        c->run();
}

std::string AppCommandList::shortcutText(ImGuiKeyChord chord)
{
    return chord == ImGuiKey_None ? std::string() : std::string(ImGui::GetKeyChordName(chord));
}

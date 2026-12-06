// MenuSpacing: roomier menus. While one lives, popups opened in its scope get more padding
// and their items more space between them (the rest of the editor stays compact, on the
// identity's 4 px grid). Construct it before BeginMainMenuBar / BeginPopupContextItem, so
// the popup window takes the padding; it pops when it goes out of scope.

#pragma once

#include "imgui.h"

#include <cmath>

class MenuSpacing
{
public:
    MenuSpacing()
    {
        const float s = ImGui::GetStyle().FontScaleDpi;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {std::round(10 * s), std::round(8 * s)});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, std::round(10 * s)});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, std::round(4 * s));
    }
    ~MenuSpacing() { ImGui::PopStyleVar(3); }
    MenuSpacing(const MenuSpacing &) = delete;
    MenuSpacing &operator=(const MenuSpacing &) = delete;
};

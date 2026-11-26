// The focus rule's visible half (docs/editor-plan.md, section 2.1): the one panel
// with focus has an accent border (the identity's pink). Call inside a panel's
// window, after its contents. Which panel has focus is ImGui's: a click focuses
// the panel under it, hovering doesn't, and a panel's own shortcuts (ImGui::Shortcut
// with the default route) reach only the focused panel.

#pragma once

#include "duality/platform/pc/monitor/monitor_style.h"

#include "imgui.h"

inline bool panelHasFocus() { return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows); }

inline void outlineFocusedPanel()
{
    if (!panelHasFocus())
        return;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 max{min.x + ImGui::GetWindowWidth(), min.y + ImGui::GetWindowHeight()};
    draw->PushClipRect(min, max, false);
    draw->AddRect({min.x + 1, min.y + 1}, {max.x - 1, max.y - 1}, monitor_style::TOP, 0, 0, 2.0f);
    draw->PopClipRect();
}

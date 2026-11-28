// The focus rule's visible half (docs/editor-plan.md, section 2.1): the one panel
// with focus has a thin accent border (the identity's pink, softened) round its contents,
// below its tab, whose own pink overline marks the top. Call inside a panel's
// window, after its contents. Which panel has focus is ImGui's: a click focuses
// the panel under it, hovering doesn't, and a panel's own shortcuts (ImGui::Shortcut
// with the default route) reach only the focused panel.

#pragma once

#include "duality/platform/pc/monitor/monitor_style.h"

#include "imgui.h"
#include "imgui_internal.h" // the docked window's tab

#include <algorithm>
#include <cmath>

inline bool panelHasFocus() { return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows); }

inline void outlineFocusedPanel()
{
    if (!panelHasFocus())
        return;
    const ImGuiWindow *window = ImGui::GetCurrentWindow();
    ImVec2 min = window->Pos;
    const ImVec2 max{min.x + window->Size.x, min.y + window->Size.y};
    min.y += window->DecoOuterSizeY1; // below the tab bar (a docked window's title bar)
    const float thickness = std::max(1.0f, std::round(ImGui::GetStyle().FontScaleDpi));
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->PushClipRect({min.x, min.y - 1}, max, false);
    draw->AddRect({min.x + thickness / 2, min.y + thickness / 2}, {max.x - thickness / 2, max.y - thickness / 2},
                  (monitor_style::TOP & ~IM_COL32_A_MASK) | (ImU32(115) << IM_COL32_A_SHIFT), 0, 0, thickness);
    draw->PopClipRect();
}

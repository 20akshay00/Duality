// The editor's spacing, in one place: every gap and padding the editor sets itself (ImGui's own
// style values are in monitor_style). Each is pixels at 100 %, on the identity's 4 px grid, and
// is scaled with the UI (FontScaleDpi: the display's scale times the editor's UI scale), rounded
// to a whole pixel so edges stay sharp. tools/check_spacing.py fails on a bare number in a
// SameLine gap or a pushed padding anywhere else, so 150 % stays 100 %, only larger.

#pragma once

#include "imgui.h"

#include <cmath>

namespace editor_metrics {

// Pixels at 100 %, at the current scale.
inline float scaled(float px) { return std::round(px * ImGui::GetStyle().FontScaleDpi); }
inline ImVec2 scaled(float x, float y) { return {scaled(x), scaled(y)}; }

// Between controls that read as one: the buttons of a segmented choice, a row of key chips, the
// rows of a dense list. The one step off the grid: 4 would part them.
inline float joined() { return scaled(2); }
// Between the controls of one group (a toggle and its field).
inline float inGroup() { return scaled(4); }
// Between groups on one bar (the scene tree's buttons and its filter).
inline float betweenGroups() { return scaled(8); }
// The least room between a toolbar's sections (the canvas: tools, views, snapping).
inline float betweenSections() { return scaled(16); }

// An icon-only button: this much on each side of the icon.
inline float iconButtonPadding() { return scaled(4); }

// Every tooltip and drag preview: a line or two of text (style.TooltipPadding, set in applyScale).
inline ImVec2 tooltipPadding() { return scaled(8, 4); }

// Menus and context menus, roomier than the rest (MenuSpacing).
inline ImVec2 menuPadding() { return scaled(12, 8); }
inline float menuItemGap() { return scaled(8); }
inline float popupRounding() { return scaled(4); }

// A message dialog (Play without a toolchain): a headline, short paragraphs, a list, buttons.
inline ImVec2 dialogPadding() { return scaled(24, 20); }
inline float dialogTextWidth() { return scaled(448); } // where its text wraps
inline float dialogParagraphGap() { return scaled(8); }
inline float dialogSectionGap() { return scaled(16); } // above a list and above the buttons

// The Docs panel: a reading page, roomier than the panels.
inline ImVec2 docsPagePadding() { return scaled(24, 16); }
inline ImVec2 docsSidebarPadding() { return scaled(8, 8); }
inline ImVec2 docsCellPadding() { return scaled(8, 6); }
inline float docsSectionGap() { return scaled(24); } // above a section's rule
inline float docsEntryGap() { return scaled(16); }   // between two declarations or members
inline float docsParagraphGap() { return scaled(4); }
inline float docsIndent() { return scaled(16); }      // a class's members under it
inline float docsChipPadding() { return scaled(4); }  // either side of inline code

// MenuSpacing: while one lives, popups opened in its scope get the menu padding and their items
// the menu gap. Construct it before BeginMainMenuBar / BeginPopupContextItem, so the popup window
// takes the padding; it pops when it goes out of scope.
class MenuSpacing
{
public:
    MenuSpacing()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, menuPadding());
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, menuItemGap()});
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, popupRounding());
    }
    ~MenuSpacing() { ImGui::PopStyleVar(3); }
    MenuSpacing(const MenuSpacing &) = delete;
    MenuSpacing &operator=(const MenuSpacing &) = delete;
};

} // namespace editor_metrics

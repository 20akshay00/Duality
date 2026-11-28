// A slimmer checkbox. ImGui's box is as tall as a frame (the font plus the frame padding,
// 8 px of it here), too chunky next to the editor's text; this one draws a box of 80 % of
// the font, centred on the same line height, so rows line up with the other widgets. Use it
// instead of ImGui::Checkbox everywhere in the editor.

#pragma once

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace editor_checkbox {

// As ImGui::Checkbox: true on the frame it changes *value. "##id" hides the rest of the label.
inline bool draw(const char *label, bool *value)
{
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *hidden = std::strstr(label, "##");
    const char *textEnd = hidden ? hidden : label + std::strlen(label);
    const float textWidth = textEnd > label ? ImGui::CalcTextSize(label, textEnd).x : 0;

    const float height = ImGui::GetFrameHeight();
    const float box = std::round(ImGui::GetFontSize() * 0.8f);
    const float width = box + (textWidth > 0 ? style.ItemInnerSpacing.x + textWidth : 0);
    ImGui::AlignTextToFramePadding();
    const bool clicked = ImGui::InvisibleButton(label, {width, height});
    if (clicked)
        *value = !*value;

    const ImVec2 at = ImGui::GetItemRectMin();
    const ImVec2 b0{at.x, std::round(at.y + (height - box) / 2)};
    const ImVec2 b1{b0.x + box, b0.y + box};
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImGuiCol fill = ImGui::IsItemActive()    ? ImGuiCol_FrameBgActive
                          : ImGui::IsItemHovered() ? ImGuiCol_FrameBgHovered
                                                   : ImGuiCol_FrameBg;
    draw->AddRectFilled(b0, b1, ImGui::GetColorU32(fill), style.FrameRounding * 0.6f);
    if (*value)
    {
        const float t = std::max(1.0f, std::round(box / 7));
        const ImVec2 tick[3] = {{b0.x + box * 0.22f, b0.y + box * 0.52f},
                                {b0.x + box * 0.42f, b0.y + box * 0.72f},
                                {b0.x + box * 0.78f, b0.y + box * 0.30f}};
        draw->AddPolyline(tick, 3, ImGui::GetColorU32(ImGuiCol_CheckMark), ImDrawFlags_None, t);
    }
    if (textWidth > 0)
        draw->AddText({b1.x + style.ItemInnerSpacing.x, at.y + style.FramePadding.y},
                      ImGui::GetColorU32(ImGuiCol_Text), label, textEnd);
    return clicked;
}

} // namespace editor_checkbox

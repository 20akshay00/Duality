#include "editor/widgets/tree_row.h"

#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_tooltip.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui_internal.h" // RenderTextEllipsis

#include <algorithm>
#include <cmath>

namespace {

// Sizes in the identity's logical pixels (times the display scale).
constexpr float ROW = 22, INDENT = 16, ARROW = 14, GAP = 5;
constexpr float MIN_NAME = 48; // the name's room a row keeps before it hides its buttons

float px(float v) { return std::round(v * ImGui::GetStyle().FontScaleDpi); }

// A pixel triangle, pointing right (folded) or down (open), centred on `c`.
void drawArrow(ImDrawList *draw, ImVec2 c, bool open, ImU32 colour)
{
    // 7 pixels across its base, 4 deep.
    const float p = iconPixel();
    if (open)
    {
        const ImVec2 o{std::round(c.x - 3.5f * p), std::round(c.y - 2.0f * p)};
        for (int r = 0; r < 4; r++)
            draw->AddRectFilled({o.x + r * p, o.y + r * p}, {o.x + (7 - r) * p, o.y + (r + 1) * p}, colour);
    }
    else
    {
        const ImVec2 o{std::round(c.x - 2.0f * p), std::round(c.y - 3.5f * p)};
        for (int k = 0; k < 4; k++)
            draw->AddRectFilled({o.x + k * p, o.y + k * p}, {o.x + (k + 1) * p, o.y + (7 - k) * p}, colour);
    }
}

} // namespace

void TreeRow::begin(const TreeRowLook &look)
{
    height_ = px(ROW);
    min_ = ImGui::GetCursorScreenPos();
    width_ = ImGui::GetContentRegionAvail().x;
    openId_ = ImGui::GetID("##open");
    // A selected row keeps the selection's colour under the mouse.
    if (look.selected)
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    ImGui::Selectable("##row", look.selected, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick,
                      {width_, height_});
    if (look.selected)
        ImGui::PopStyleColor();
    // Its clicks, now: a menu or a drag the caller opens next changes ImGui's "last item".
    focused_ = ImGui::IsItemFocused();
    hovered_ = ImGui::IsItemHovered();
    clicked_ = ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right);
    doubleClicked_ = hovered_ && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    if (hovered_ && !look.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        editor_tooltip::text("%s", look.tooltip.c_str());
}

TreeRowEvents TreeRow::end(const TreeRowLook &look, const std::function<void()> &nameField)
{
    TreeRowEvents ev;
    ImGuiStorage *storage = ImGui::GetStateStorage();
    bool open = storage->GetBool(openId_, look.defaultOpen);
    if (look.forceOpen && !open)
    {
        open = true;
        storage->SetBool(openId_, true);
    }
    bool onButton = false; // the row's own buttons overlap it: a click on one isn't a click on the row
    if (focused_ && look.hasChildren)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            storage->SetBool(openId_, open = false);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            storage->SetBool(openId_, open = true);
    }

    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float h = height_, indent = px(INDENT), arrow = px(ARROW);
    const float midY = min_.y + h / 2;
    // Indent guides: one faint line per level above.
    for (int k = 0; k < look.depth; k++)
    {
        const float x = std::round(min_.x + k * indent + arrow / 2);
        draw->AddLine({x, min_.y}, {x, min_.y + h}, monitor_style::LINE, 1.0f);
    }
    // The fold arrow, its own button.
    const float arrowX = min_.x + look.depth * indent;
    if (look.hasChildren)
    {
        ImGui::SetCursorScreenPos({arrowX, min_.y});
        if (ImGui::InvisibleButton("##fold", {arrow, h}))
            storage->SetBool(openId_, open = !open);
        onButton |= ImGui::IsItemHovered();
        const ImU32 c = ImGui::IsItemHovered() ? monitor_style::INK : monitor_style::MUTED;
        drawArrow(draw, {arrowX + arrow / 2, midY}, open || look.showOpen, c);
    }
    // The icon.
    const float iconX = arrowX + arrow, s = iconSize();
    if (look.icon)
        drawIcon(draw, {iconX, std::round(midY - s / 2)}, *look.icon, 0, look.iconAlpha);

    // Buttons at the right end, right to left, as many as leave the name some room (a narrow
    // panel hides them, the leftmost first, rather than draw them over the icon).
    const float nameX = iconX + s + px(GAP);
    float right = min_.x + width_ - px(4);
    const float bw = s + px(6);
    size_t shown = look.buttons.size();
    while (shown > 0 && right - float(shown) * bw < nameX + px(MIN_NAME))
        shown--;
    for (size_t i = 0; i < shown; i++)
    {
        const TreeRowButton &b = look.buttons[i];
        right -= bw;
        ImGui::SetCursorScreenPos({right, min_.y});
        if (ImGui::InvisibleButton(b.id.c_str(), {bw, h}))
            ev.button = int(i);
        const bool hovered = ImGui::IsItemHovered();
        onButton |= hovered;
        if (b.icon)
            drawIcon(draw, {right + (bw - s) / 2, std::round(midY - s / 2)}, *b.icon,
                     hovered ? monitor_style::BOTTOM : b.colour);
        if (hovered && !b.tooltip.empty())
            editor_tooltip::text("%s", b.tooltip.c_str());
    }

    // The name (or the field that renames it), ending in "..." before the buttons when it's cut.
    if (look.renaming && nameField)
    {
        const float fh = ImGui::GetFrameHeight();
        ImGui::SetCursorScreenPos({nameX - px(4), std::round(midY - fh / 2)});
        ImGui::SetNextItemWidth(std::max(px(40), right - nameX));
        nameField();
    }
    else
    {
        const float textY = std::round(midY - ImGui::GetFontSize() / 2), end = right - px(2);
        if (end > nameX)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, look.nameColour ? look.nameColour : monitor_style::INK);
            ImGui::RenderTextEllipsis(draw, {nameX, textY}, {end, textY + ImGui::GetFontSize()}, end,
                                      look.name.c_str(), nullptr, nullptr);
            ImGui::PopStyleColor();
        }
    }

    ev.select = clicked_ && !onButton;
    ev.doubleClicked = doubleClicked_ && !onButton;
    ImGui::SetCursorScreenPos({min_.x, min_.y + h});
    ImGui::Dummy({0, 0});
    ev.open = open || look.showOpen;
    return ev;
}

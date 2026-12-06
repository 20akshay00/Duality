// TreeRow: one row of the editor's trees (the scene tree, the FileSystem panel), drawn the
// same way in both: indent guides, a pixel fold arrow, a 16x16 icon, the name (or a field
// that renames it), and icon buttons at the right end. Left / Right fold and unfold the
// focused row; the open state is kept in ImGui's storage, by the row's ID.
//
// Use: begin(look), then give the row's selectable whatever it needs as ImGui's "last
// item" (a drag source, a drop target, a context menu), then end(look). Clicks are read in
// begin, before those change the last item; a click on one of the row's buttons isn't a
// click on the row.

#pragma once

#include "imgui.h"

#include <functional>
#include <string>
#include <vector>

struct EditorIcon;

struct TreeRowButton
{
    std::string id;                 // unique in the row ("##visible")
    const EditorIcon *icon = nullptr;
    ImU32 colour = 0;               // its tint; the hover colour when hovered
    std::string tooltip;
};

struct TreeRowLook
{
    std::string name;
    std::string tooltip;               // after a short hover on the row ("" for none)
    const EditorIcon *icon = nullptr;
    float iconAlpha = 1.0f;
    ImU32 nameColour = 0;              // 0: the ink colour
    int depth = 0;
    bool hasChildren = false;
    bool defaultOpen = true;
    bool forceOpen = false;            // open it now (and keep it open)
    bool showOpen = false;             // show its children whatever the fold (a filter is on)
    bool selected = false;
    bool renaming = false;             // draw the name field instead of the name
    std::vector<TreeRowButton> buttons; // at the right end, right to left
};

struct TreeRowEvents
{
    bool open = false;          // draw its children
    bool select = false;        // clicked, left or right, on the row
    bool doubleClicked = false;
    int button = -1;            // the index of the button clicked, or -1
};

class TreeRow
{
public:
    // The row's selectable: the item for the caller's drag source, drop target and menu.
    void begin(const TreeRowLook &look);
    // The rest of the row; `nameField` draws the rename field when look.renaming.
    TreeRowEvents end(const TreeRowLook &look, const std::function<void()> &nameField = {});

private:
    ImVec2 min_{};
    float width_ = 0, height_ = 0;
    bool focused_ = false, hovered_ = false, clicked_ = false, doubleClicked_ = false;
    ImGuiID openId_ = 0;
};

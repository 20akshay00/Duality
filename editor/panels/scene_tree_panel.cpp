#include "editor/app/editor_tooltip.h"
#include "editor/panels/scene_tree_panel.h"

#include "editor/app/editor_icons.h"
#include "editor/app/menu_spacing.h"
#include "editor/app/text_input.h"
#include "editor/document/move_node_command.h"
#include "editor/document/rename_node_command.h"
#include "editor/document/scene_paths.h"
#include "editor/document/set_editable_children_command.h"
#include "editor/document/set_properties_command.h"
#include "editor/panels/panel_focus.h"
#include "editor/project/type_catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace {

// Sizes in the identity's logical pixels (times the display scale).
constexpr float ROW = 22, INDENT = 16, ARROW = 14, GAP = 5;

float scale() { return ImGui::GetStyle().FontScaleDpi; }
float px(float v) { return std::round(v * scale()); }

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Is the row at `path` (from the root) above the one at `target`, so it must be open to show it?
bool above(const std::string &path, const std::string &target)
{
    if (path.empty())
        return !target.empty();
    return target.size() > path.size() && target.compare(0, path.size(), path) == 0 && target[path.size()] == '/';
}

const CatalogMember *visibleProperty(const std::string &type, const TypeCatalog &catalog)
{
    for (const CatalogType *c : catalog.chain(type))
        for (const CatalogMember &m : c->properties)
            if (m.name == "visible")
                return &m;
    return nullptr;
}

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

// --- The panel ----------------------------------------------------------------------------------

std::string SceneTreePanel::draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands,
                                 const SceneTextSource &sources, const std::vector<std::string> &openable,
                                 const TypeCatalog &catalog)
{
    toOpen_.clear();
    catalog_ = &catalog;
    ImGui::Begin("Scene");
    toolbar(commands);
    if (!doc || doc->nodeCount() == 0)
    {
        ImGui::TextDisabled("No scene open. Open one from Scenes.");
        outlineFocusedPanel();
        ImGui::End();
        return "";
    }
    sources_ = &sources;
    openable_ = &openable;
    if (doc != insidesDoc_ || doc->revision() != insidesRevision_)
    {
        insides_.clear();
        insidesDoc_ = doc;
        insidesRevision_ = doc->revision();
    }
    if (renamingIn_ != doc)
        renaming_ = -1;

    // A new selection (from the canvas, or here): unfold the rows above it, this frame.
    revealing_ = false;
    if (doc != shownDoc_ || doc->selected != shownNode_ || doc->selectedInner != shownInner_)
    {
        shownDoc_ = doc;
        shownNode_ = doc->selected;
        shownInner_ = doc->selectedInner;
        reveal_ = doc->selected >= 0 && doc->selected < doc->nodeCount() ? doc->selectedPath() : "";
        revealing_ = !reveal_.empty();
    }

    // Panel keys: only while this panel has focus. A node inside an instance isn't renamed here.
    if (doc->selected >= 0 && doc->selectedInner.empty() && renaming_ < 0 && ImGui::Shortcut(ImGuiKey_F2))
        startRename(*doc, doc->selected);
    pendingMove_ = {};
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
    ImGui::BeginChild("rows", {0, 0}, ImGuiChildFlags_None);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 0});
    if (!filtered() || nodeShows(*doc, 0))
        drawNode(*doc, 0, 0, log, commands);
    else
        ImGui::TextDisabled("No node matches \"%s\".", filter_.c_str());
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (pendingMove_.node > 0)
        doc->execute(std::make_unique<MoveNodeCommand>(pendingMove_.node, pendingMove_.parent, pendingMove_.position));
    outlineFocusedPanel();
    ImGui::End();
    return toOpen_;
}

bool SceneTreePanel::iconButton(const char *id, const EditorIcon &icon, float width, bool enabled, const char *tooltip)
{
    const float h = ImGui::GetFrameHeight();
    ImGui::BeginDisabled(!enabled);
    const bool clicked = ImGui::Button(id, {width, h});
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    const float s = iconSize();
    const ImU32 colour = !enabled ? monitor_style::FAINT : hovered ? monitor_style::BOTTOM : monitor_style::INK;
    drawIcon(ImGui::GetWindowDrawList(), {(min.x + max.x - s) / 2, (min.y + max.y - s) / 2}, icon, colour);
    if (hovered && tooltip)
        editor_tooltip::text("%s", tooltip);
    return clicked && enabled;
}

void SceneTreePanel::toolbar(AppCommandList &commands)
{
    // [+] [instance]  filter ...  [script]
    const float w = iconSize() + px(10);
    auto commandButton = [&](const char *id, const char *command, const EditorIcon &icon) {
        const AppCommand *c = commands.find(command);
        std::string tip = c ? c->label : command;
        if (c && c->shortcut != ImGuiKey_None)
            tip += "  " + AppCommandList::shortcutText(c->shortcut);
        if (iconButton(id, icon, w, c && c->isEnabled(), tip.c_str()))
            commands.run(command);
    };
    ImGui::PushStyleColor(ImGuiCol_Button, 0);
    commandButton("##add", "node.add", editorIcons().ui("add"));
    ImGui::SameLine(0, px(2));
    commandButton("##instance", "node.instance", editorIcons().ui("instance"));
    ImGui::SameLine(0, px(6));
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - w - px(8));
    textInput("##filter", filter_, ImGuiInputTextFlags_None, "Filter nodes");
    ImGui::SameLine(0, px(6));
    commandButton("##script", "node.attachScript", editorIcons().ui("script"));
    ImGui::PopStyleColor();
    ImGui::Dummy({0, px(2)});
}

// --- Filtering -----------------------------------------------------------------------------------

bool SceneTreePanel::matches(const std::string &name, const std::string &type) const
{
    const std::string f = lower(filter_);
    return lower(name).find(f) != std::string::npos || lower(type).find(f) != std::string::npos;
}

bool SceneTreePanel::insideShows(const InstanceInside &inside) const
{
    if (matches(inside.name, inside.type))
        return true;
    if (!inside.instanceOf.empty())
        return false; // a nested instance is one node
    for (const InstanceInside &c : inside.children)
        if (insideShows(c))
            return true;
    return false;
}

bool SceneTreePanel::nodeShows(const SceneDocument &doc, int index)
{
    if (matches(doc.nodeName(index), doc.nodeType(index)))
        return true;
    const OrderedJson &entry = doc.node(index);
    if (entry.contains("instance") && entry["instance"].is_string() && entry.value("editable", false))
        for (const InstanceInside &inside : insidesOf(entry["instance"].get<std::string>()))
            if (insideShows(inside))
                return true;
    for (int child : doc.childrenOf(index))
        if (nodeShows(doc, child))
            return true;
    return false;
}

// --- Rows ----------------------------------------------------------------------------------------

void SceneTreePanel::rowBegin(const RowLook &look)
{
    rowHeight_ = px(ROW);
    rowMin_ = ImGui::GetCursorScreenPos();
    rowWidth_ = ImGui::GetContentRegionAvail().x;
    rowOpenId_ = ImGui::GetID("##open");
    // A selected row keeps the selection's colour under the mouse.
    if (look.selected)
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    ImGui::Selectable("##row", look.selected, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick,
                      {rowWidth_, rowHeight_});
    if (look.selected)
        ImGui::PopStyleColor();
    // Its clicks, now: a menu or a drag the caller opens next changes ImGui's "last item".
    rowFocused_ = ImGui::IsItemFocused();
    rowHovered_ = ImGui::IsItemHovered();
    rowClicked_ = ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right);
    rowDoubleClicked_ = rowHovered_ && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    if (rowHovered_ && !look.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        editor_tooltip::text("%s", look.tooltip.c_str());
}

SceneTreePanel::RowEvents SceneTreePanel::rowEnd(const RowLook &look, const std::function<void()> &nameField)
{
    RowEvents ev;
    ImGuiStorage *storage = ImGui::GetStateStorage();
    bool open = storage->GetBool(rowOpenId_, look.defaultOpen);
    if (look.forceOpen && !open)
    {
        open = true;
        storage->SetBool(rowOpenId_, true);
    }
    bool onButton = false; // the row's own buttons overlap it: a click on one isn't a click on the row
    if (rowFocused_ && look.hasChildren)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            storage->SetBool(rowOpenId_, open = false);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            storage->SetBool(rowOpenId_, open = true);
    }

    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float h = rowHeight_, indent = px(INDENT), arrow = px(ARROW);
    const float midY = rowMin_.y + h / 2;
    // Indent guides: one faint line per level above.
    for (int k = 0; k < look.depth; k++)
    {
        const float x = std::round(rowMin_.x + k * indent + arrow / 2);
        draw->AddLine({x, rowMin_.y}, {x, rowMin_.y + h}, monitor_style::LINE, 1.0f);
    }
    // The fold arrow, its own button.
    const float arrowX = rowMin_.x + look.depth * indent;
    if (look.hasChildren)
    {
        ImGui::SetCursorScreenPos({arrowX, rowMin_.y});
        if (ImGui::InvisibleButton("##fold", {arrow, h}))
            storage->SetBool(rowOpenId_, open = !open);
        onButton |= ImGui::IsItemHovered();
        const ImU32 c = ImGui::IsItemHovered() ? monitor_style::INK : monitor_style::MUTED;
        drawArrow(draw, {arrowX + arrow / 2, midY}, open || filtered(), c);
    }
    // The icon.
    const float iconX = arrowX + arrow, s = iconSize();
    drawIcon(draw, {iconX, std::round(midY - s / 2)}, editorIcons().node(look.type, *catalog_), 0, look.inside ? 0.55f : 1.0f);

    // Buttons at the right end, right to left: visibility, script, open scene.
    float right = rowMin_.x + rowWidth_ - px(4);
    const float bw = s + px(6);
    auto rowButton = [&](const char *id, const EditorIcon &icon, ImU32 colour, const char *tip) {
        right -= bw;
        ImGui::SetCursorScreenPos({right, rowMin_.y});
        const bool clicked = ImGui::InvisibleButton(id, {bw, h});
        const bool hovered = ImGui::IsItemHovered();
        onButton |= hovered;
        drawIcon(draw, {right + (bw - s) / 2, std::round(midY - s / 2)}, icon, hovered ? monitor_style::BOTTOM : colour);
        if (hovered)
            editor_tooltip::text("%s", tip);
        return clicked;
    };
    if (look.visible >= 0)
        ev.toggleVisible = look.visible ? rowButton("##visible", editorIcons().ui("eye"), monitor_style::MUTED, "Hide (visible)")
                                        : rowButton("##visible", editorIcons().ui("eye_shut"), monitor_style::FAINT, "Show (visible)");
    if (look.script)
        ev.openScript = rowButton("##script", editorIcons().ui("script"), monitor_style::MUTED, "Open script");
    if (!look.openScene.empty())
    {
        const std::string tip = "Open " + look.openScene;
        ev.openScene = rowButton("##openScene", editorIcons().ui("open_scene"), monitor_style::MUTED, tip.c_str());
    }

    // The name (or the field that renames it), clipped before the buttons.
    const float nameX = iconX + s + px(GAP);
    if (look.renaming && nameField)
    {
        const float fh = ImGui::GetFrameHeight();
        ImGui::SetCursorScreenPos({nameX - px(4), std::round(midY - fh / 2)});
        ImGui::SetNextItemWidth(std::max(px(40), right - nameX));
        nameField();
    }
    else
    {
        const ImU32 c = look.inside ? monitor_style::MUTED : monitor_style::INK;
        draw->PushClipRect({nameX, rowMin_.y}, {right - px(2), rowMin_.y + h}, true);
        draw->AddText({nameX, std::round(midY - ImGui::GetFontSize() / 2)}, c, look.name.c_str());
        draw->PopClipRect();
    }

    ev.select = rowClicked_ && !onButton;
    ev.doubleClicked = rowDoubleClicked_ && !onButton;
    ImGui::SetCursorScreenPos({rowMin_.x, rowMin_.y + h});
    ImGui::Dummy({0, 0});
    ev.open = open || filtered();
    return ev;
}

// --- Nodes ---------------------------------------------------------------------------------------

void SceneTreePanel::startRename(SceneDocument &doc, int index)
{
    renaming_ = index;
    renamingIn_ = &doc;
    newName_ = doc.nodeName(index);
    focusField_ = true;
}

void SceneTreePanel::renameField(SceneDocument &doc, int index, OutputLog &log)
{
    if (focusField_)
    {
        ImGui::SetKeyboardFocusHere();
        focusField_ = false;
    }
    const bool enter = textInput("##name", newName_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    const std::string problem = doc.renameProblem(index, newName_);
    if (!problem.empty() && ImGui::IsItemActive())
        editor_tooltip::text("%s", problem.c_str());
    if (enter || ImGui::IsItemDeactivatedAfterEdit())
    {
        if (newName_ != doc.nodeName(index))
        {
            if (problem.empty())
                doc.execute(std::make_unique<RenameNodeCommand>(index, newName_));
            else
                log.warning("Not renamed: " + problem);
        }
        renaming_ = -1;
    }
    else if (ImGui::IsItemDeactivated()) // Esc, or a click elsewhere without a change
        renaming_ = -1;
}

const std::vector<InstanceInside> &SceneTreePanel::insidesOf(const std::string &sceneName)
{
    auto it = insides_.find(sceneName);
    if (it == insides_.end())
        it = insides_.emplace(sceneName, instanceInsides(sceneName, *sources_)).first;
    return it->second;
}

bool SceneTreePanel::canOpen(const std::string &name) const
{
    return std::find(openable_->begin(), openable_->end(), name) != openable_->end();
}

void SceneTreePanel::openMenuItem(const std::string &name)
{
    if (canOpen(name))
    {
        if (ImGui::MenuItem(("Open " + name).c_str()))
            toOpen_ = name;
    }
    else
    {
        ImGui::MenuItem(("Open " + name).c_str(), nullptr, false, false);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            editor_tooltip::text("A map's scene: it is made from its file in maps/ (edit it in Tiled).");
    }
}

void SceneTreePanel::drawNode(SceneDocument &doc, int index, int depth, OutputLog &log, AppCommandList &commands)
{
    const std::vector<int> children = doc.childrenOf(index);
    const OrderedJson &entry = doc.node(index);
    const std::string instance =
        entry.contains("instance") && entry["instance"].is_string() ? entry["instance"].get<std::string>() : "";
    // An instance shows its insides only with "Editable children" (Godot's way); the root
    // as an instance (an inherited scene) too.
    const bool editable = !instance.empty() && entry.value("editable", false);
    const std::vector<InstanceInside> *insides = editable ? &insidesOf(instance) : nullptr;
    const std::string path = doc.nodePath(index);

    RowLook look;
    look.name = doc.nodeName(index);
    look.type = instance.empty() ? entry.value("type", std::string()) : "instance: " + instance;
    look.depth = depth;
    look.hasChildren = !children.empty() || (insides && !insides->empty());
    if (filtered())
    {
        // Only what shows below counts.
        look.hasChildren = false;
        if (insides)
            for (const InstanceInside &inside : *insides)
                look.hasChildren |= insideShows(inside);
        for (int child : children)
            look.hasChildren |= nodeShows(doc, child);
    }
    look.defaultOpen = true;
    look.forceOpen = revealing_ && above(path, reveal_);
    look.selected = doc.selected == index && doc.selectedInner.empty();
    look.renaming = renaming_ == index;
    if (const CatalogType *t = catalog_->find(look.type))
    {
        look.script = t->game && !t->file.empty();
        look.tooltip = t->game ? look.type + " #  (" + t->base + ")" : look.type;
    }
    else
        look.tooltip = instance.empty() ? look.type : "Instance of " + instance;
    if (!instance.empty() && canOpen(instance))
        look.openScene = instance;
    const CatalogMember *visible = instance.empty() ? visibleProperty(look.type, *catalog_) : nullptr;
    bool defaultVisible = true;
    if (visible)
    {
        defaultVisible = !visible->defaultValue.is_boolean() || visible->defaultValue.get<bool>();
        const OrderedJson &props = entry.contains("props") ? entry["props"] : OrderedJson::object();
        const bool shown = props.contains("visible") && props["visible"].is_boolean() ? props["visible"].get<bool>()
                                                                                      : defaultVisible;
        look.visible = shown ? 1 : 0;
    }

    ImGui::PushID(index);
    rowBegin(look);
    if (revealing_ && look.selected)
        ImGui::SetScrollHereY(0.5f);
    if (index > 0 && !look.renaming && ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload("DL_NODE", &index, sizeof index);
        ImGui::TextUnformatted(look.name.c_str());
        ImGui::EndDragDropSource();
    }
    dropTarget(doc, index);
    {
        const MenuSpacing spacing;
        if (ImGui::BeginPopupContextItem("node"))
        {
            commands.menuItem("node.add");
            commands.menuItem("node.instance");
            ImGui::Separator();
            if (ImGui::MenuItem("Rename", "F2"))
                startRename(doc, index);
            commands.menuItem("node.duplicate");
            commands.menuItem("node.delete");
            ImGui::Separator();
            commands.menuItem("node.attachScript");
            commands.menuItem("node.openScript");
            if (!instance.empty())
            {
                ImGui::Separator();
                if (ImGui::MenuItem("Editable children", nullptr, editable))
                {
                    doc.execute(std::make_unique<SetEditableChildrenCommand>(index, !editable));
                    if (editable && doc.selected == index)
                        doc.select(index); // a node inside it was selected: the instance now
                }
                openMenuItem(instance);
            }
            ImGui::EndPopup();
        }
    }
    const RowEvents ev = rowEnd(look, [&] { renameField(doc, index, log); });
    if (ev.select || ev.openScript || ev.toggleVisible)
        doc.select(index);
    if (ev.doubleClicked)
        startRename(doc, index);
    if (ev.openScript)
        commands.run("node.openScript");
    if (ev.openScene)
        toOpen_ = instance;
    if (ev.toggleVisible)
    {
        const bool show = look.visible == 0;
        OrderedJson values = OrderedJson::object();
        values["visible"] = show == defaultVisible ? OrderedJson() : OrderedJson(show);
        doc.execute(std::make_unique<SetPropertiesCommand>(index, "", values, show ? "Show " + look.name : "Hide " + look.name));
    }

    if (ev.open && look.hasChildren)
    {
        if (insides)
            for (const InstanceInside &inside : *insides)
                if (!filtered() || insideShows(inside))
                    drawInside(doc, index, inside, depth + 1, commands);
        for (int child : children)
            if (!filtered() || nodeShows(doc, child))
                drawNode(doc, child, depth + 1, log, commands);
    }
    ImGui::PopID();
}

void SceneTreePanel::drawInside(SceneDocument &doc, int owner, const InstanceInside &inside, int depth,
                                AppCommandList &commands)
{
    const std::string ownerPath = doc.nodePath(owner);
    const std::string path = ownerPath.empty() ? inside.path : ownerPath + "/" + inside.path;

    RowLook look;
    look.name = inside.name;
    look.type = inside.type;
    look.depth = depth;
    look.inside = true;
    look.hasChildren = inside.instanceOf.empty() && !inside.children.empty(); // a nested instance is one node
    if (filtered() && look.hasChildren)
    {
        look.hasChildren = false;
        for (const InstanceInside &child : inside.children)
            look.hasChildren |= insideShows(child);
    }
    look.defaultOpen = inside.instanceOf.empty();
    look.forceOpen = revealing_ && above(path, reveal_);
    look.selected = doc.selected == owner && doc.selectedInner == inside.path;
    const CatalogType *t = catalog_->find(inside.type);
    look.script = t && t->game && !t->file.empty();
    look.tooltip = (inside.instanceOf.empty() ? inside.type : "Instance of " + inside.instanceOf) + "\nInside " +
                   doc.nodeName(owner) + ": changes are overrides on it.";
    if (!inside.instanceOf.empty() && canOpen(inside.instanceOf))
        look.openScene = inside.instanceOf;

    ImGui::PushID(inside.path.c_str());
    rowBegin(look);
    if (revealing_ && look.selected)
        ImGui::SetScrollHereY(0.5f);
    {
        const MenuSpacing spacing;
        if (!inside.instanceOf.empty() && ImGui::BeginPopupContextItem("inside"))
        {
            openMenuItem(inside.instanceOf);
            ImGui::EndPopup();
        }
    }
    const RowEvents ev = rowEnd(look, {});
    if (ev.select || ev.openScript)
        doc.select(owner, inside.path);
    if (ev.openScript)
        commands.run("node.openScript");
    if (ev.openScene)
        toOpen_ = inside.instanceOf;
    if (ev.open && look.hasChildren)
        for (const InstanceInside &child : inside.children)
            if (!filtered() || insideShows(child))
                drawInside(doc, owner, child, depth + 1, commands);
    ImGui::PopID();
}

void SceneTreePanel::dropTarget(SceneDocument &doc, int index)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    const ImGuiPayload *payload =
        ImGui::AcceptDragDropPayload("DL_NODE", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
    if (payload && payload->DataSize == sizeof(int))
    {
        const int dragged = *static_cast<const int *>(payload->Data);
        // Where in the row: upper quarter before, lower quarter after, else inside.
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const float y = (ImGui::GetMousePos().y - min.y) / std::max(1.0f, max.y - min.y);
        enum class Zone { Before, Inside, After } zone = y < 0.25f ? Zone::Before : y > 0.75f ? Zone::After : Zone::Inside;
        if (index == 0)
            zone = Zone::Inside; // nothing goes beside the root
        const bool intoItself = scene_paths::isInside(doc.nodePath(index), doc.nodePath(dragged));
        if (dragged != index && !intoItself)
        {
            ImDrawList *draw = ImGui::GetWindowDrawList();
            if (zone == Zone::Inside)
                draw->AddRect(min, max, monitor_style::BOTTOM, 0, 0, 2.0f);
            else
            {
                const float ly = zone == Zone::Before ? min.y : max.y;
                draw->AddLine({min.x, ly}, {max.x, ly}, monitor_style::BOTTOM, 2.0f);
            }
            if (payload->IsDelivery())
            {
                if (zone == Zone::Inside)
                    pendingMove_ = {dragged, index, -1};
                else
                {
                    const int parent = doc.parentOf(index);
                    std::vector<int> siblings = doc.childrenOf(parent);
                    siblings.erase(std::remove(siblings.begin(), siblings.end(), dragged), siblings.end());
                    const int at = int(std::find(siblings.begin(), siblings.end(), index) - siblings.begin());
                    pendingMove_ = {dragged, parent, zone == Zone::Before ? at : at + 1};
                }
            }
        }
    }
    ImGui::EndDragDropTarget();
}

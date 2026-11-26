#include "editor/panels/scene_tree_panel.h"

#include "editor/app/text_input.h"
#include "editor/document/move_node_command.h"
#include "editor/document/rename_node_command.h"
#include "editor/document/scene_paths.h"
#include "editor/panels/panel_focus.h"

#include <algorithm>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// Is the row at `path` (from the root) above the one at `target`, so it must be open to show it?
bool above(const std::string &path, const std::string &target)
{
    if (path.empty())
        return !target.empty();
    return target.size() > path.size() && target.compare(0, path.size(), path) == 0 && target[path.size()] == '/';
}

} // namespace

std::string SceneTreePanel::draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands,
                                 const SceneTextSource &sources, const std::vector<std::string> &openable)
{
    toOpen_.clear();
    ImGui::Begin("Scene");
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
    drawNode(*doc, 0, log, commands);
    if (pendingMove_.node > 0)
        doc->execute(std::make_unique<MoveNodeCommand>(pendingMove_.node, pendingMove_.parent, pendingMove_.position));
    outlineFocusedPanel();
    ImGui::End();
    return toOpen_;
}

void SceneTreePanel::startRename(SceneDocument &doc, int index)
{
    renaming_ = index;
    renamingIn_ = &doc;
    newName_ = doc.nodeName(index);
    focusField_ = true;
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

bool SceneTreePanel::openButton(const std::string &name)
{
    // A square at the row's right end: a box with an arrow out of its corner.
    const float size = ImGui::GetTextLineHeight(); // a row's height: the tree's rows stay evenly spaced
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - size));
    const bool clicked = ImGui::InvisibleButton("open", {size, size});
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 min = ImGui::GetItemRectMin();
    const float s = size, u = s / 16.0f;
    const ImU32 c = hovered ? monitor_style::BOTTOM : monitor_style::MUTED;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 o{min.x + 3 * u, min.y + 3 * u};
    draw->AddLine({o.x + 5 * u, o.y}, o, c, 1.5f);
    draw->AddLine(o, {o.x, o.y + 10 * u}, c, 1.5f);
    draw->AddLine({o.x, o.y + 10 * u}, {o.x + 10 * u, o.y + 10 * u}, c, 1.5f);
    draw->AddLine({o.x + 10 * u, o.y + 10 * u}, {o.x + 10 * u, o.y + 5 * u}, c, 1.5f);
    draw->AddLine({o.x + 4 * u, o.y + 6 * u}, {o.x + 10 * u, o.y}, c, 1.5f);
    draw->AddLine({o.x + 6 * u, o.y}, {o.x + 10 * u, o.y}, c, 1.5f);
    draw->AddLine({o.x + 10 * u, o.y}, {o.x + 10 * u, o.y + 4 * u}, c, 1.5f);
    if (hovered)
        ImGui::SetTooltip("Open %s", name.c_str());
    return clicked;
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
            ImGui::SetTooltip("A map's scene: it is made from its file in maps/ (edit it in Tiled).");
    }
}

void SceneTreePanel::drawNode(SceneDocument &doc, int index, OutputLog &log, AppCommandList &commands)
{
    const std::vector<int> children = doc.childrenOf(index);
    const OrderedJson &entry = doc.node(index);
    const std::string instance =
        entry.contains("instance") && entry["instance"].is_string() ? entry["instance"].get<std::string>() : "";
    // An instance as the root (an inherited scene) shows its insides too.
    const std::vector<InstanceInside> *insides = instance.empty() ? nullptr : &insidesOf(instance);
    const bool hasRows = !children.empty() || (insides && !insides->empty());

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (!insides || insides->empty())
        flags |= ImGuiTreeNodeFlags_DefaultOpen; // an instance starts folded
    if (!hasRows)
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (doc.selected == index && doc.selectedInner.empty())
        flags |= ImGuiTreeNodeFlags_Selected;
    const std::string path = doc.nodePath(index);
    if (revealing_ && above(path, reveal_))
        ImGui::SetNextItemOpen(true);

    ImGui::PushID(index);
    bool open;
    if (renaming_ == index)
    {
        // The name as a text field, in the row.
        open = ImGui::TreeNodeEx("##row", flags | ImGuiTreeNodeFlags_AllowOverlap, "%s", "");
        ImGui::SameLine();
        if (focusField_)
        {
            ImGui::SetKeyboardFocusHere();
            focusField_ = false;
        }
        ImGui::SetNextItemWidth(-1);
        const bool enter = textInput("##name", newName_, ImGuiInputTextFlags_EnterReturnsTrue |
                                                             ImGuiInputTextFlags_AutoSelectAll);
        const std::string problem = doc.renameProblem(index, newName_);
        if (!problem.empty() && ImGui::IsItemActive())
            ImGui::SetTooltip("%s", problem.c_str());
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
    else
    {
        open = ImGui::TreeNodeEx("##row", flags | ImGuiTreeNodeFlags_AllowOverlap, "%s", doc.nodeName(index).c_str());
        if (revealing_ && doc.selected == index && doc.selectedInner.empty())
            ImGui::SetScrollHereY(0.5f);
        if ((ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) && !ImGui::IsItemToggledOpen())
            doc.select(index);
        if (index > 0 && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload("DL_NODE", &index, sizeof index);
            ImGui::TextUnformatted(doc.nodeName(index).c_str());
            ImGui::EndDragDropSource();
        }
        dropTarget(doc, index);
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
                openMenuItem(instance);
            }
            ImGui::EndPopup();
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            startRename(doc, index);
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::MUTED), "%s", doc.nodeType(index).c_str());
        if (!instance.empty() && canOpen(instance) && openButton(instance))
            toOpen_ = instance;
    }
    if (open && hasRows)
    {
        if (insides)
            for (const InstanceInside &inside : *insides)
                drawInside(doc, index, inside);
        for (int child : children)
            drawNode(doc, child, log, commands);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

void SceneTreePanel::drawInside(SceneDocument &doc, int owner, const InstanceInside &inside)
{
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_AllowOverlap;
    if (inside.children.empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    const bool selected = doc.selected == owner && doc.selectedInner == inside.path;
    if (selected)
        flags |= ImGuiTreeNodeFlags_Selected;
    const std::string ownerPath = doc.nodePath(owner);
    const std::string path = ownerPath.empty() ? inside.path : ownerPath + "/" + inside.path;
    if (revealing_ && above(path, reveal_))
        ImGui::SetNextItemOpen(true);

    ImGui::PushID(inside.path.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::MUTED));
    const bool open = ImGui::TreeNodeEx("##inside", flags, "%s", inside.name.c_str());
    ImGui::PopStyleColor();
    if (revealing_ && selected)
        ImGui::SetScrollHereY(0.5f);
    if ((ImGui::IsItemClicked() || ImGui::IsItemClicked(ImGuiMouseButton_Right)) && !ImGui::IsItemToggledOpen())
        doc.select(owner, inside.path);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("Inside %s: changes are overrides on it.", doc.nodeName(owner).c_str());
    if (!inside.instanceOf.empty() && ImGui::BeginPopupContextItem("inside"))
    {
        openMenuItem(inside.instanceOf);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::TextColored(colour(monitor_style::MUTED), "%s", inside.type.c_str());
    if (!inside.instanceOf.empty() && canOpen(inside.instanceOf) && openButton(inside.instanceOf))
        toOpen_ = inside.instanceOf;
    if (open && !inside.children.empty())
    {
        for (const InstanceInside &child : inside.children)
            drawInside(doc, owner, child);
        ImGui::TreePop();
    }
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

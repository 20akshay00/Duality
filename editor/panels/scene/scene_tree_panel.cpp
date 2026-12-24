#include "editor/panels/scene/scene_tree_panel.h"

#include "editor/document/scene_queries/canvas_flags.h"
#include "editor/document/scene_queries/process_modes.h"
#include "editor/document/value_edits/set_canvas_flag_command.h"

#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/tree_edits/add_root_node_command.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "editor/document/tree_edits/rename_node_command.h"
#include "editor/document/value_edits/set_editable_children_command.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "editor/project/node_types/script_template.h"
#include "editor/project/node_types/type_catalog.h"
#include "editor/widgets/asset_drag.h"
#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/text_input.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace {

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

} // namespace

// --- The panel ----------------------------------------------------------------------------------

std::string SceneTreePanel::draw(SceneDocument *doc, OutputLog &log, AppCommandList &commands,
                                 const SceneTextSource &sources, const std::vector<std::string> &openable,
                                 const TypeCatalog &catalog)
{
    toOpen_.clear();
    catalog_ = &catalog;
    if (!ImGui::Begin("Scene")) // hidden (another tab of its dock, or collapsed): nothing to work out
    {
        ImGui::End();
        return "";
    }
    toolbar(commands);
    if (remote && remoteTabs())
    {
        drawRemote(*remote);
        outlineFocusedPanel();
        ImGui::End();
        return "";
    }
    if (!doc || doc->nodeCount() == 0)
    {
        if (doc)
            rootChoices(*doc, commands, catalog);
        else
            ImGui::TextDisabled("No scene open. Open one from FileSystem, or make one: File > New scene.");
        outlineFocusedPanel();
        ImGui::End();
        return "";
    }
    sources_ = &sources;
    openable_ = &openable;
    if (doc != insidesDoc_ || doc->revision() != insidesRevision_)
    {
        insides_.clear();
        sceneModes_.clear();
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
    pendingAdd_ = {};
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
        doc->execute(std::make_unique<MoveNodeCommand>(pendingMove_.node, pendingMove_.parent, pendingMove_.position,
                                                       pendingMove_.inner, pendingMove_.innerNames));
    if (pendingAdd_.parent >= 0)
        doc->execute(std::make_unique<AddNodeCommand>(pendingAdd_.parent, pendingAdd_.node, pendingAdd_.inner,
                                                      pendingAdd_.innerNames));
    outlineFocusedPanel();
    ImGui::End();
    return toOpen_;
}

// An empty scene (a new one): its root, Godot's way. The three common roots at once; any other
// type through the add-node dialog (the "scene.chooseRoot" command).
void SceneTreePanel::rootChoices(SceneDocument &doc, AppCommandList &commands, const TypeCatalog &catalog)
{
    ImGui::TextDisabled("Choose the scene's root node:");
    ImGui::Dummy({0, editor_metrics::inGroup()});
    struct RootChoice
    {
        const char *label, *type;
    };
    static const RootChoice CHOICES[] = {
        {"2D scene", "Node2D"}, {"3D scene", "Node3D"}, {"User interface", "Control"}, {"Other node...", nullptr}};
    const float pad = editor_metrics::iconButtonPadding();
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0.0f, 0.5f});
    for (const RootChoice &c : CHOICES)
    {
        // Room for the icon at the left of the label.
        const std::string label = std::string(c.label) + "##root";
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {iconSize() + pad + pad + pad, ImGui::GetStyle().FramePadding.y});
        const bool clicked = ImGui::Button(label.c_str(), {-1, 0});
        ImGui::PopStyleVar();
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const EditorIcon &icon = c.type ? editorIcons().node(c.type, catalog) : editorIcons().ui("add");
        drawIcon(ImGui::GetWindowDrawList(), {min.x + pad, (min.y + max.y - iconSize()) / 2}, icon,
                 c.type ? 0 : monitor_style::INK);
        if (clicked && c.type)
            doc.execute(std::make_unique<AddRootNodeCommand>(c.type));
        else if (clicked)
            commands.run("scene.chooseRoot");
        ImGui::Dummy({0, editor_metrics::joined()});
    }
    ImGui::PopStyleVar();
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
        ImGui::SetTooltip("%s", tooltip);
    return clicked && enabled;
}

void SceneTreePanel::toolbar(AppCommandList &commands)
{
    // [+] [instance]  filter ...  [script]
    const float w = iconSize() + 2 * editor_metrics::iconButtonPadding();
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
    ImGui::SameLine(0, editor_metrics::joined());
    commandButton("##instance", "node.instance", editorIcons().ui("instance"));
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - w - editor_metrics::betweenGroups());
    textInput("##filter", filter_, ImGuiInputTextFlags_None, "Filter nodes");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    commandButton("##script", "node.attachScript", editorIcons().ui("script"));
    ImGui::PopStyleColor();
    ImGui::Dummy({0, editor_metrics::joined()});
}

// --- Filtering -----------------------------------------------------------------------------------

bool SceneTreePanel::remoteTabs()
{
    remoteTab_ = false;
    if (ImGui::BeginTabBar("##localRemote"))
    {
        if (ImGui::BeginTabItem("Local"))
            ImGui::EndTabItem();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("This scene, as its file has it");
        if (ImGui::BeginTabItem("Remote"))
        {
            remoteTab_ = true;
            ImGui::EndTabItem();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("The running game's nodes, live; the Inspector shows and changes their values");
        ImGui::EndTabBar();
    }
    return remoteTab_;
}

bool SceneTreePanel::remoteShows(const RemoteNode &node) const
{
    if (matches(node.name, node.type))
        return true;
    for (const RemoteNode &c : node.children)
        if (remoteShows(c))
            return true;
    return false;
}

void SceneTreePanel::drawRemote(RemoteScene &remote)
{
    if (!remote.hasTree())
    {
        ImGui::TextDisabled("Asking the game...");
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
    ImGui::BeginChild("remoteRows", {0, 0}, ImGuiChildFlags_None);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 0});
    bool any = false;
    for (const RemoteNode &root : remote.roots())
        if (!filtered() || remoteShows(root))
        {
            ImGui::PushID(root.engine.c_str());
            drawRemoteNode(remote, root, 0);
            ImGui::PopID();
            any = true;
        }
    if (!any)
        ImGui::TextDisabled(filtered() ? "No node matches \"%s\"." : "The game has no scene.", filter_.c_str());
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void SceneTreePanel::drawRemoteNode(RemoteScene &remote, const RemoteNode &node, int depth)
{
    // Rows are told apart by name, not by id: a fold stays as it was across F5's restart.
    ImGui::PushID(node.name.c_str());
    TreeRowLook look;
    look.name = node.name;
    look.tooltip = node.type + (node.engine.empty() ? "" : "\n" + node.engine + " engine's tree");
    look.icon = &editorIcons().node(node.type, *catalog_);
    look.depth = depth;
    look.hasChildren = !node.children.empty();
    look.defaultOpen = depth < 2;
    look.showOpen = filtered();
    look.selected = node.id == remote.selected();
    row_.begin(look);
    const TreeRowEvents events = row_.end(look);
    if (events.select)
        remote.select(node.id);
    if (events.open || filtered())
        for (const RemoteNode &c : node.children)
            if (!filtered() || remoteShows(c))
                drawRemoteNode(remote, c, depth + 1);
    ImGui::PopID();
}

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
    const bool instance = entry.contains("instance") && entry["instance"].is_string();
    if (instance && entry.value("editable", false))
        for (const InstanceInside &inside : insidesOf(entry["instance"].get<std::string>()))
            if (insideShows(inside))
                return true;
    // Its children only, not a scan of the scene: every row asks this of its subtree on each
    // frame while the filter is on, so a scan made that N^2 per level of the tree.
    for (int child : doc.childrenOf(index))
        if (nodeShows(doc, child))
            return true;
    if (instance) // the nodes added inside it (rare): childrenOf leaves them out
        for (int i = 1; i < doc.nodeCount(); i++)
            if (doc.parentOf(i) == index && !doc.innerParentOf(i).empty() && nodeShows(doc, i))
                return true;
    return false;
}

// --- Rows ----------------------------------------------------------------------------------------

// The row as TreeRow draws it: the type's icon, greyed inside an instance; its buttons.
TreeRowLook SceneTreePanel::treeLook(const RowLook &look) const
{
    TreeRowLook t;
    t.name = look.name;
    t.tooltip = look.tooltip;
    t.icon = &editorIcons().node(look.type, *catalog_);
    t.iconAlpha = look.inside ? 0.55f : 1.0f;
    t.nameColour = look.inside ? monitor_style::MUTED : 0;
    t.depth = look.depth;
    t.hasChildren = look.hasChildren;
    t.defaultOpen = look.defaultOpen;
    t.forceOpen = look.forceOpen;
    t.showOpen = filtered();
    t.selected = look.selected;
    t.renaming = look.renaming;
    if (!look.processMode.empty())
        t.buttons.push_back({"##processMode", &editorIcons().ui("pause"), monitor_style::MUTED,
                             "processMode: " + look.processMode + ". Click to select it"});
    if (look.locked)
        t.buttons.push_back({"##locked", &editorIcons().ui("lock"), monitor_style::MUTED,
                             "Locked: the canvas can't select or move it, nor what's under it. Click to unlock"});
    if (look.grouped)
        t.buttons.push_back({"##grouped", &editorIcons().ui("group"), monitor_style::MUTED,
                             "Grouped: a click on its children in the canvas selects it. Click to ungroup"});
    if (look.visible == 1)
        t.buttons.push_back({"##visible", &editorIcons().ui("eye"), monitor_style::MUTED, "Hide (visible)"});
    else if (look.visible == 0)
        t.buttons.push_back({"##visible", &editorIcons().ui("eye_shut"), monitor_style::FAINT, "Show (visible)"});
    if (look.script)
        t.buttons.push_back({"##script", &editorIcons().ui("script"), monitor_style::MUTED, "Open script"});
    if (!look.openScene.empty())
        t.buttons.push_back({"##openScene", &editorIcons().ui("open_scene"), monitor_style::MUTED, "Open " + look.openScene});
    if (!look.warning.empty())
        t.buttons.push_back({"##warning", &editorIcons().ui("warning"), monitor_style::WARN, look.warning});
    return t;
}

void SceneTreePanel::rowBegin(const RowLook &look)
{
    rowLook_ = treeLook(look);
    row_.begin(rowLook_);
}

SceneTreePanel::RowEvents SceneTreePanel::rowEnd(const RowLook &, const std::function<void()> &nameField)
{
    const TreeRowEvents t = row_.end(rowLook_, nameField);
    RowEvents ev;
    ev.open = t.open;
    ev.doubleClicked = t.doubleClicked;
    const std::string button = t.button >= 0 ? rowLook_.buttons[size_t(t.button)].id : "";
    ev.select = t.select || button == "##processMode"; // the Inspector then shows it
    ev.toggleVisible = button == "##visible";
    ev.openScript = button == "##script";
    ev.openScene = button == "##openScene";
    ev.unlock = button == "##locked";
    ev.ungroup = button == "##grouped";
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
            ImGui::SetTooltip("A map's scene: it is made from its file in maps/ (edit it in Tiled).");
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
    // Nodes this file added inside it keep its insides shown (they hang from them).
    bool addedInside = false;
    if (!instance.empty())
        for (int i = index + 1; i < doc.nodeCount() && !addedInside; i++)
            addedInside = doc.parentOf(i) == index && !doc.innerParentOf(i).empty();
    const std::vector<InstanceInside> *insides = editable || addedInside ? &insidesOf(instance) : nullptr;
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
    look.selected = doc.isSelected(index);
    look.renaming = renaming_ == index;
    look.processMode = process_modes::differingFromParent(doc.file(), index, [this](const std::string &scene) {
        auto it = sceneModes_.find(scene);
        if (it == sceneModes_.end())
            it = sceneModes_.emplace(scene, process_modes::ofSceneRoot(scene, *sources_)).first;
        return it->second;
    });
    look.locked = canvas_flags::has(doc.file(), index, CanvasFlag::Locked);
    look.grouped = canvas_flags::has(doc.file(), index, CanvasFlag::Grouped);
    if (const CatalogType *t = catalog_->find(look.type))
    {
        look.script = t->game && !t->file.empty();
        look.tooltip = t->game ? look.type + " #  (" + t->base + ")" : look.type;
    }
    else
        look.tooltip = instance.empty() ? look.type : "Instance of " + instance;
    if (!instance.empty() && canOpen(instance))
        look.openScene = instance;
    if (warnings && index < int(warnings->size()))
        for (const std::string &w : (*warnings)[size_t(index)])
            look.warning += (look.warning.empty() ? "" : "\n") + w;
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
        const editor_metrics::MenuSpacing spacing;
        if (ImGui::BeginPopupContextItem("node"))
        {
            commands.menuItem("node.add");
            commands.menuItem("node.instance");
            ImGui::Separator();
            if (ImGui::MenuItem("Rename", "F2"))
                startRename(doc, index);
            commands.menuItem("node.copy");
            commands.menuItem("node.cut");
            commands.menuItem("node.paste");
            commands.menuItem("node.duplicate");
            commands.menuItem("node.copyPath");
            commands.menuItem("node.moveUp");
            commands.menuItem("node.moveDown");
            commands.menuItem("node.reparentNew");
            commands.menuItem("node.makeRoot");
            commands.menuItem("node.saveBranch");
            commands.menuItem("node.makeLocal");
            commands.menuItem("node.delete");
            ImGui::Separator();
            commands.menuItem("node.changeType");
            commands.menuItem("node.attachScript");
            commands.menuItem("node.detachScript");
            commands.menuItem("node.openScript");
            ImGui::Separator();
            for (const char *id : {"node.lock", "node.unlock", "node.group", "node.ungroup"})
                if (const AppCommand *c = commands.find(id); c && c->isEnabled())
                    commands.menuItem(id);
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
    {
        const ImGuiIO &io = ImGui::GetIO();
        if (ev.select && io.KeyCtrl)
            doc.toggleSelected(index);
        else if (ev.select && io.KeyShift && doc.selected >= 0 && doc.selectedInner.empty())
        {
            // The rows between the main one and this one (file order is the tree's).
            std::vector<int> range{index};
            for (int i = std::min(index, doc.selected); i <= std::max(index, doc.selected); ++i)
                if (i != index)
                    range.push_back(i);
            doc.selectMany(range);
        }
        else if (!(io.MouseClicked[ImGuiMouseButton_Right] && doc.isSelected(index)))
            doc.select(index);
    }
    if (ev.doubleClicked)
        startRename(doc, index);
    if (ev.openScript)
        commands.run("node.openScript");
    if (ev.openScene)
        toOpen_ = instance;
    if (ev.unlock || ev.ungroup)
        doc.execute(std::make_unique<SetCanvasFlagCommand>(std::vector<int>{index},
                                                           ev.unlock ? CanvasFlag::Locked : CanvasFlag::Grouped, false));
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
                    drawInside(doc, index, inside, depth + 1, log, commands);
        for (int child : children)
            if (!filtered() || nodeShows(doc, child))
                drawNode(doc, child, depth + 1, log, commands);
    }
    ImGui::PopID();
}

void SceneTreePanel::drawInside(SceneDocument &doc, int owner, const InstanceInside &inside, int depth, OutputLog &log,
                                AppCommandList &commands)
{
    // The nodes this file added here (Godot's editable children): drawn as its own, under the inside.
    const std::vector<int> added = inside.instanceOf.empty() ? doc.childrenInside(owner, inside.path) : std::vector<int>{};
    const std::string ownerPath = doc.nodePath(owner);
    const std::string path = ownerPath.empty() ? inside.path : ownerPath + "/" + inside.path;

    RowLook look;
    look.name = inside.name;
    look.type = inside.type;
    look.depth = depth;
    look.inside = true;
    look.hasChildren = inside.instanceOf.empty() && (!inside.children.empty() || !added.empty()); // a nested instance is one node
    if (filtered() && look.hasChildren)
    {
        look.hasChildren = false;
        for (const InstanceInside &child : inside.children)
            look.hasChildren |= insideShows(child);
        for (int a : added)
            look.hasChildren |= nodeShows(doc, a);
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
        const editor_metrics::MenuSpacing spacing;
        if (!inside.instanceOf.empty() && ImGui::BeginPopupContextItem("inside"))
        {
            openMenuItem(inside.instanceOf);
            ImGui::EndPopup();
        }
    }
    if (inside.instanceOf.empty())
        dropTarget(doc, owner, inside.path);
    const RowEvents ev = rowEnd(look, {});
    if (ev.select || ev.openScript)
        doc.select(owner, inside.path);
    if (ev.openScript)
        commands.run("node.openScript");
    if (ev.openScene)
        toOpen_ = inside.instanceOf;
    if (ev.open && look.hasChildren)
    {
        for (const InstanceInside &child : inside.children)
            if (!filtered() || insideShows(child))
                drawInside(doc, owner, child, depth + 1, log, commands);
        for (int a : added)
            if (!filtered() || nodeShows(doc, a))
                drawNode(doc, a, depth + 1, log, commands);
    }
    ImGui::PopID();
}

std::vector<std::string> SceneTreePanel::insideNames(const SceneDocument &doc, int index, const std::string &inner)
{
    const OrderedJson &entry = doc.node(index);
    if (!entry.contains("instance") || !entry["instance"].is_string())
        return {};
    return insideChildNames(insidesOf(entry["instance"].get<std::string>()), inner);
}

void SceneTreePanel::dropTarget(SceneDocument &doc, int index, const std::string &inner)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    // An asset from the FileSystem panel: a Sprite2D or an instance, as this node's child.
    std::optional<OrderedJson> asset;
    if (std::optional<std::string> texture = asset_drag::accept(asset_drag::TEXTURE))
        asset = OrderedJson{{"name", assetNodeName(*texture)},
                            {"type", "Sprite2D"},
                            {"props", OrderedJson{{"texture", *texture}}}};
    else if (std::optional<std::string> scene = asset_drag::accept(asset_drag::SCENE))
        asset = OrderedJson{{"name", assetNodeName(*scene)}, {"instance", *scene}};
    else if (std::optional<std::string> model = asset_drag::accept(asset_drag::MODEL))
        asset = OrderedJson{{"name", assetNodeName(*model)}, {"instance", *model}};
    if (asset)
        pendingAdd_ = {index, *asset, inner, insideNames(doc, index, inner)};
    const ImGuiPayload *payload =
        ImGui::AcceptDragDropPayload("DL_NODE", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
    if (payload && payload->DataSize == sizeof(int))
    {
        const int dragged = *static_cast<const int *>(payload->Data);
        // Where in the row: upper quarter before, lower quarter after, else inside.
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const float y = (ImGui::GetMousePos().y - min.y) / std::max(1.0f, max.y - min.y);
        enum class Zone { Before, Inside, After } zone = y < 0.25f ? Zone::Before : y > 0.75f ? Zone::After : Zone::Inside;
        if (index == 0 || !inner.empty())
            zone = Zone::Inside; // nothing goes beside the root, nor beside an instance's own nodes
        const std::string targetPath = inner.empty() ? doc.nodePath(index) : doc.nodePath(index) + "/" + inner;
        const bool intoItself = scene_paths::isInside(targetPath, doc.nodePath(dragged));
        if ((dragged != index || !inner.empty()) && !intoItself)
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
                    pendingMove_ = {dragged, index, -1, inner, insideNames(doc, index, inner)};
                else
                {
                    const int parent = doc.parentOf(index);
                    const std::string parentInner = doc.innerParentOf(index);
                    std::vector<int> siblings = doc.siblingsOf(index);
                    siblings.erase(std::remove(siblings.begin(), siblings.end(), dragged), siblings.end());
                    const int at = int(std::find(siblings.begin(), siblings.end(), index) - siblings.begin());
                    pendingMove_ = {dragged, parent, zone == Zone::Before ? at : at + 1, parentInner,
                                    insideNames(doc, parent, parentInner)};
                }
            }
        }
    }
    ImGui::EndDragDropTarget();
}

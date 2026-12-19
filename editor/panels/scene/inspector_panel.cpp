#include "duality/render/3d/animation_data.h"
#include "duality/render/3d/skeleton_data.h"
#include "editor/canvas/preview/animation_preview.h"
#include "editor/canvas/preview/particles_preview.h"
#include "editor/document/value_edits/set_screen_plan_command.h"
#include "editor/panels/scene/inspector_panel.h"

#include "editor/document/undo/command_group.h"
#include "editor/document/value_edits/set_scene_settings_command.h"

#include "editor/document/scene_queries/instance_insides.h"
#include "editor/document/scene_queries/node_groups.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/value_edits/set_group_membership_command.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "editor/project/node_types/animatable_members.h"
#include "editor/project/node_types/property_label.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/text_input.h"

#include "imgui_internal.h" // RenderTextEllipsis

#include <algorithm>
#include <set>
#include <vector>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

// Does the type (or a base) have this property?
bool hasProperty(const TypeCatalog &catalog, const std::string &type, const std::string &property)
{
    for (const CatalogType *t : catalog.chain(type))
        for (const CatalogMember &m : t->properties)
            if (m.name == property)
                return true;
    return false;
}

} // namespace

void InspectorPanel::commit(SceneDocument &doc, const std::string &property, const OrderedJson &value)
{
    OrderedJson values = OrderedJson::object();
    values[property] = value;
    const std::string label = (value.is_null() ? "Reset " : "Set ") + property;
    // Several nodes selected: the others whose type has the property get it too, as one step.
    auto group = std::make_unique<CommandGroup>(label);
    group->add(std::make_unique<SetPropertiesCommand>(doc.selected, doc.selectedInner, values, label));
    for (int n : doc.alsoSelected)
        if (catalog_ && hasProperty(*catalog_, resolveNodeValues(doc.file(), n, "", sources_).type, property))
            group->add(std::make_unique<SetPropertiesCommand>(n, "", values, label));
    doc.execute(std::move(group));
}

void InspectorPanel::row(SceneDocument &doc, const CatalogMember &m, const OrderedJson &own,
                         const OrderedJson &inherited, const std::string &instanceOf, const TypeCatalog &catalog,
                         const InspectorChoices &choices, ImFont *bold)
{
    const bool isOwn = own.contains(m.name), isInherited = inherited.contains(m.name);
    const OrderedJson &value = isOwn ? own[m.name] : isInherited ? inherited[m.name] : m.defaultValue;
    ImGui::PushID(m.name.c_str());
    ImGui::TableNextRow();

    // The name: bold when this file sets it, cyan when the instanced scene does.
    ImGui::TableNextColumn();
    if (isOwn && bold)
        ImGui::PushFont(bold, 0.0f);
    // The label, ending in "..." where the column is too narrow (the tooltip has it whole).
    const std::string label = propertyLabel(m.name);
    {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
        const ImVec2 at{cursor.x, cursor.y + ImGui::GetStyle().FramePadding.y}; // level with the field's text
        ImGui::Dummy({width, h});
        ImGui::PushStyleColor(ImGuiCol_Text, colour(!isOwn && isInherited ? monitor_style::BOTTOM : monitor_style::INK));
        ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), at, {at.x + width, at.y + h}, at.x + width,
                                  label.c_str(), nullptr, nullptr);
        ImGui::PopStyleColor();
    }
    if (isOwn && bold)
        ImGui::PopFont();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
    {
        // As Godot's: the property as code names it, its type and default; then what it's for.
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30);
        ImGui::TextColored(colour(monitor_style::BOTTOM), "Property");
        ImGui::SameLine();
        if (bold)
            ImGui::PushFont(bold, 0.0f);
        ImGui::TextUnformatted(m.name.c_str());
        if (bold)
            ImGui::PopFont();
        const std::string type = m.type == "enum" ? m.enumName : m.type;
        if (!type.empty())
        {
            ImGui::SameLine(0, 0);
            ImGui::TextColored(colour(monitor_style::MUTED), ": %s = %s", type.c_str(),
                               m.defaultValue.is_null() ? "none" : compactJson(m.defaultValue).c_str());
        }
        if (!m.summary.empty())
            ImGui::TextUnformatted(m.summary.c_str());
        if (isInherited)
            ImGui::TextColored(colour(monitor_style::BOTTOM), "%s sets it to %s", instanceOf.c_str(),
                               compactJson(inherited[m.name]).c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    // The field.
    ImGui::TableNextColumn();
    if (std::optional<OrderedJson> changed = editor_.draw(m, value, catalog, choices))
    {
        // A Polygon shape needs points (the engine refuses one with none): a 16 px square
        // to start from, in the same undo step, to edit on the canvas.
        const auto hasPoints = [&](const OrderedJson &v) {
            return v.contains("polygon") && v["polygon"].is_array() && !v["polygon"].empty();
        };
        if (m.name == "shape" && *changed == "Polygon" && !hasPoints(own) && !hasPoints(inherited))
        {
            OrderedJson values = OrderedJson::object();
            values["shape"] = *changed;
            values["polygon"] = OrderedJson::array({{-8, -8}, {8, -8}, {8, 8}, {-8, 8}});
            doc.execute(std::make_unique<SetPropertiesCommand>(doc.selected, doc.selectedInner, values, "Set shape"));
        }
        else
            commit(doc, m.name, *changed);
    }

    // A key at the Animation panel's playhead, with the value shown.
    ImGui::TableNextColumn();
    if (keying)
    {
        const float h = ImGui::GetFrameHeight();
        const std::string keyType = animatableType(catalog, nodeType_, m.name);
        if (keyType.empty())
            ImGui::Dummy({h, h});
        else
        {
            if (ImGui::InvisibleButton("key", {h, h}))
                keyRequest = KeyRequest{nodePath_, keyType, m.name, value};
            const ImVec2 c{(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
                           (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f};
            const float r = std::round(h * 0.25f);
            const ImVec2 p[4] = {{c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}};
            if (ImGui::IsItemHovered())
            {
                ImGui::GetWindowDrawList()->AddConvexPolyFilled(p, 4, monitor_style::TOP);
                ImGui::SetTooltip("Key it at the Animation panel's playhead");
            }
            else
                ImGui::GetWindowDrawList()->AddPolyline(p, 4, monitor_style::MUTED, ImDrawFlags_Closed, 1.0f);
        }
        if (isOwn)
            ImGui::SameLine(0, 0);
    }
    // Back to the inherited value or the default.
    if (isOwn)
    {
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0}))
            commit(doc, m.name, nullptr);
        if (ImGui::IsItemHovered())
        {
            if (isInherited)
                ImGui::SetTooltip("Back to what %s sets", instanceOf.c_str());
            else
                ImGui::SetTooltip("Back to the default");
        }
    }
    ImGui::PopID();
}

void InspectorPanel::draw(SceneDocument *doc, const TypeCatalog &catalog, const InspectorChoices &baseChoices,
                          const SceneTextSource &sources, ImFont *bold)
{
    ImGui::Begin("Inspector");
    if (updating)
        ImGui::TextColored(colour(monitor_style::WARN), "Updating the game's types...");
    if (!doc || doc->selected < 0 || doc->selected >= doc->nodeCount())
    {
        ImGui::TextDisabled("Nothing selected.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    catalog_ = &catalog;
    sources_ = sources;
    const NodeValues values = resolveNodeValues(doc->file(), doc->selected, doc->selectedInner, sources);
    const std::string path = doc->selectedPath();
    const std::string name = path.empty() ? doc->nodeName(0) : path.substr(path.rfind('/') + 1);

    // The header: name, type, where it comes from.
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
    ImGui::TextUnformatted(name.c_str());
    ImGui::PopFont();
    const CatalogType *type = catalog.find(values.type);
    std::string typeLine = values.type.empty() ? "unknown type" : values.type;
    if (type && type->game)
        typeLine += "  #";
    if (!values.instanceOf.empty())
        typeLine += doc->selectedInner.empty() ? "   instance of " + values.instanceOf
                                               : "   inside " + doc->nodeName(doc->selected);
    ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", typeLine.c_str());
    if (!doc->alsoSelected.empty())
        ImGui::TextDisabled("and %d more selected: a change goes to each that has the property",
                            int(doc->alsoSelected.size()));
    if (type && type->game && !type->file.empty())
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("Open script"))
            openScript = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s, line %d, in the code editor", type->file.c_str(), type->line);
    }
    if (!path.empty())
        ImGui::TextColored(colour(monitor_style::MUTED), "path: %s", path.c_str());
    if (!doc->selectedInner.empty())
        ImGui::TextColored(colour(monitor_style::MUTED), "Changes are saved as overrides on '%s'.",
                           doc->nodeName(doc->selected).c_str());
    if (doc->selectedInner.empty())
        for (const std::string &w : warnings)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::WARN));
            ImGui::TextWrapped("Warning: %s", w.c_str());
            ImGui::PopStyleColor();
        }
    ImGui::Separator();

    // NodePath choices, as paths from this node: this scene's own nodes; for a node
    // inside an instance, the nodes of that instance (what its scene can name).
    InspectorChoices choices = baseChoices;
    if (const std::optional<ScreenPlanSpec> own = SetScreenPlanCommand::read(doc->file())) // its own plan's layers
    {
        choices.screenLayers.clear();
        for (int bg = 0; bg < BG_COUNT; bg++)
            if (!own->names[bg].empty())
                choices.screenLayers.push_back(own->names[bg]);
    }
    // A text value as set here, else by the instanced scene, else "".
    const auto textOf = [](const NodeValues &v, const char *property) {
        for (const OrderedJson *props : {&v.own, &v.inherited})
            if (props->is_object() && props->contains(property) && (*props)[property].is_string())
                return (*props)[property].get<std::string>();
        return std::string();
    };
    // @animation: the player's model's animations; @bone: the parent skeleton's bones, or for a
    // player (its boneMask) the bones its model's animations pose.
    const bool isPlayer = catalog.isA(values.type, "AnimationPlayer");
    if (isPlayer)
    {
        for (const AnimationData *a : animationsOf(textOf(values, "library")))
        {
            choices.animations.push_back(animationShortName(*a));
            if (const SkeletonData *s = choices.bones.empty() ? SkeletonData::find(a->skeletonId) : nullptr)
                choices.bones = boneNamesOf(s->name);
        }
        for (const std::string &name : keyframeAnimationsOf(textOf(values, "library")))
            choices.animations.push_back(name);
    }
    nodePath_ = path;
    nodeType_ = values.type;
    if (catalog.isA(values.type, "BoneAttachment3D"))
    {
        // Its parent: inside the same instance, or a node of this file, or (added inside an
        // instance) the node there.
        const std::string &inner = doc->selectedInner;
        const int owner = inner.empty() ? doc->parentOf(doc->selected) : doc->selected;
        const std::string parentInner = !inner.empty()
                                            ? (inner.rfind('/') == std::string::npos ? "" : inner.substr(0, inner.rfind('/')))
                                            : doc->innerParentOf(doc->selected);
        const NodeValues parent = owner >= 0 ? resolveNodeValues(doc->file(), owner, parentInner, sources) : NodeValues{};
        if (catalog.isA(parent.type, "Skeleton3D"))
            choices.bones = boneNamesOf(textOf(parent, "bones"));
    }

    if (doc->selectedInner.empty())
        for (int i = 0; i < doc->nodeCount(); i++)
        {
            if (i != doc->selected)
                choices.nodes.push_back(
                    {i == 0 ? doc->nodeName(0) : doc->nodePath(i), scene_paths::relativePath(path, doc->nodePath(i))});
        }
    else
    {
        const OrderedJson &owner = doc->node(doc->selected);
        const std::string instance = owner.value("instance", std::string());
        choices.nodes.push_back({doc->nodeName(doc->selected), scene_paths::relativePath(doc->selectedInner, "")});
        std::vector<const InstanceInside *> todo;
        const std::vector<InstanceInside> insides = instanceInsides(instance, sources);
        for (const InstanceInside &i : insides)
            todo.push_back(&i);
        while (!todo.empty())
        {
            const InstanceInside *i = todo.back();
            todo.pop_back();
            if (i->path != doc->selectedInner)
                choices.nodes.push_back({i->path, scene_paths::relativePath(doc->selectedInner, i->path)});
            for (const InstanceInside &c : i->children)
                todo.push_back(&c);
        }
        std::sort(choices.nodes.begin() + 1, choices.nodes.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
    }

    std::set<std::string> known;
    auto table = [&](const std::vector<const CatalogMember *> &members) {
        if (members.empty() ||
            !ImGui::BeginTable("props", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
            return;
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.15f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight() * (keying ? 2 : 1));
        for (const CatalogMember *m : members)
            row(*doc, *m, values.own, values.inherited, values.instanceOf, catalog, choices, bold);
        ImGui::EndTable();
    };

    // Each class's properties, base first; groups fold.
    const std::vector<const CatalogType *> chain = catalog.chain(values.type);
    // @showIf: a property shown only while another has one of some values (a shape's fields).
    // In a one-screen scene, `screens` is hidden: the scene's screen decides (SceneTree::pinScreens).
    const bool singleScreen = SetSceneSettingsCommand::read(doc->file()).layout == SceneLayout::Single;
    auto shown = [&](const CatalogMember &m) {
        if (singleScreen && m.name == "screens")
            return false;
        if (m.showIf.empty())
            return true;
        OrderedJson v;
        if (values.own.contains(m.showIf))
            v = values.own[m.showIf];
        else if (values.inherited.contains(m.showIf))
            v = values.inherited[m.showIf];
        else
            for (const CatalogType *c : chain)
                for (const CatalogMember &other : c->properties)
                    if (other.name == m.showIf)
                        v = other.defaultValue;
        const std::string now = v.is_string() ? v.get<std::string>() : compactJson(v);
        return std::find(m.showIfValues.begin(), m.showIfValues.end(), now) != m.showIfValues.end();
    };
    for (const CatalogType *c : chain)
    {
        if (c->properties.empty())
            continue;
        ImGui::PushID(c->name.c_str());
        const std::string heading = c->game ? c->name + "  #" : c->name;
        if (ImGui::CollapsingHeader(heading.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            std::vector<const CatalogMember *> plain;
            std::vector<std::string> groups;
            for (const CatalogMember &m : c->properties)
            {
                known.insert(m.name);
                if (!shown(m))
                    continue;
                if (m.group.empty())
                    plain.push_back(&m);
                else if (std::find(groups.begin(), groups.end(), m.group) == groups.end())
                    groups.push_back(m.group);
            }
            table(plain);
            for (const std::string &g : groups)
            {
                std::vector<const CatalogMember *> inGroup;
                int set = 0;
                for (const CatalogMember &m : c->properties)
                    if (m.group == g && shown(m))
                    {
                        inGroup.push_back(&m);
                        set += int(values.own.contains(m.name));
                    }
                const std::string label = (set ? g + "  (" + std::to_string(set) + " set)" : g) + "###" + g;
                if (ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth))
                {
                    table(inGroup);
                    ImGui::TreePop();
                }
            }
        }
        else
            for (const CatalogMember &m : c->properties)
                known.insert(m.name);
        ImGui::PopID();
    }

    // What the file sets that the type doesn't have (a typo, a removed property, or an
    // unknown type): editable as JSON, and removable.
    std::vector<CatalogMember> others;
    for (auto it = values.own.begin(); it != values.own.end(); ++it)
        if (!known.count(it.key()))
        {
            CatalogMember m;
            m.name = it.key();
            m.summary = values.type.empty() ? "" : "Not a property of " + values.type + ": the game will report it.";
            others.push_back(m);
        }
    if (!others.empty())
    {
        ImGui::SeparatorText(chain.empty() ? "Properties" : "Not in the type");
        std::vector<const CatalogMember *> list;
        for (const CatalogMember &m : others)
            list.push_back(&m);
        ImGui::PushID("others");
        table(list);
        ImGui::PopID();
    }
    if (chain.empty() && others.empty())
        ImGui::TextDisabled("%s", values.type.empty() ? "Its scene can't be read." : "The type isn't known (build the game once).");
    if (doc->selectedInner.empty())
        groupsSection(*doc, sources);
    else
        ImGui::TextDisabled("Groups of a node inside an instance are set in its scene.");
    if (isPlayer)
        animationSection(path, textOf(values, "library"));
    if (catalog.isA(values.type, "Particles2D"))
        particlesSection(path);

    outlineFocusedPanel();
    ImGui::End();
}

void InspectorPanel::groupsSection(SceneDocument &doc, const SceneTextSource &sources)
{
    const std::vector<std::string> own = node_groups::own(doc.file(), doc.selected);
    std::vector<std::string> inherited;
    for (const std::string &g : node_groups::fromInstance(doc.file(), doc.selected, sources))
        if (std::find(own.begin(), own.end(), g) == own.end())
            inherited.push_back(g);
    const size_t total = own.size() + inherited.size();
    const std::string heading = (total ? "Groups  (" + std::to_string(total) + ")" : std::string("Groups")) + "###groups";
    if (!ImGui::CollapsingHeader(heading.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        return;
    ImGui::PushID("groups");
    std::vector<int> nodes{doc.selected};
    nodes.insert(nodes.end(), doc.alsoSelected.begin(), doc.alsoSelected.end());

    for (const std::string &g : inherited)
    {
        ImGui::TextColored(colour(monitor_style::BOTTOM), "%s", g.c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Set by its scene; remove it there.");
    }
    std::string removed;
    for (const std::string &g : own)
    {
        ImGui::PushID(g.c_str());
        if (ImGui::Button("x", {ImGui::GetFrameHeight(), 0}))
            removed = g;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(nodes.size() > 1 ? "Remove every selected node from '%s'" : "Remove it from '%s'",
                              g.c_str());
        ImGui::SameLine(0, editor_metrics::inGroup());
        ImGui::TextUnformatted(g.c_str());
        ImGui::PopID();
    }
    if (!removed.empty())
        doc.execute(std::make_unique<SetGroupMembershipCommand>(nodes, removed, false));

    // A new group for every selected node: Enter or Add.
    const std::string problem = node_groups::problem(newGroup_);
    ImGui::SetNextItemWidth(-ImGui::CalcTextSize("Add").x - ImGui::GetStyle().FramePadding.x * 2 -
                            editor_metrics::inGroup());
    bool add = textInput("##new", newGroup_, ImGuiInputTextFlags_EnterReturnsTrue, "group name, like burnable");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginDisabled(!problem.empty());
    add = ImGui::Button("Add") || add;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", !problem.empty() ? problem.c_str()
                                                  : nodes.size() > 1 ? "Put every selected node in this group"
                                                                     : "Put this node in the group; the game finds it with "
                                                                       "tree()->forEachInGroup(\"name\", ...)");
    if (add && problem.empty())
    {
        doc.execute(std::make_unique<SetGroupMembershipCommand>(nodes, newGroup_, true));
        newGroup_.clear();
    }
    ImGui::PopID();
}

void InspectorPanel::particlesSection(const std::string &path)
{
    if (!ImGui::CollapsingHeader("Particles", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    const bool playing = particlesPreview && particlesPreview->playing(path);
    ImGui::BeginDisabled(!particlesPreview);
    if (ImGui::Button(playing ? "Stop" : "Play", {-1, 0}))
    {
        if (playing)
            particlesPreview->stop();
        else
            particlesPreview->play(path);
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(playing ? "Back to the scene as it is"
                                  : "Plays it in the canvas, as if emitting; a one-shot repeats. Changes show "
                                    "while it plays (not saved)");
}

void InspectorPanel::animationSection(const std::string &playerPath, const std::string &library)
{
    if (!ImGui::CollapsingHeader("Animations", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    const std::vector<const AnimationData *> animations = animationsOf(library);
    if (animations.empty())
    {
        if (library.empty())
            ImGui::TextDisabled("No library: set the model's name.");
        else
            ImGui::TextDisabled("Model '%s' has no animations.", library.c_str());
        return;
    }
    if (!ImGui::BeginTable("animations", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
        return;
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("length", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Stop").x * 2.2f);
    for (const AnimationData *a : animations)
    {
        const std::string name = animationShortName(*a);
        ImGui::PushID(name.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name.c_str());
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colour(monitor_style::MUTED), "%.2f s%s", double(a->length()) / a->fps,
                           a->loop ? ", loops" : "");
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%d samples at %d a second, %d bones: %d bytes of ROM", a->frameCount, a->fps,
                                 a->boneCount, a->frameCount * a->boneCount * int(sizeof(BonePose)));
        ImGui::TableNextColumn();
        const bool playing = animationPreview && animationPreview->playing(playerPath, name);
        ImGui::BeginDisabled(!animationPreview);
        if (ImGui::Button(playing ? "Stop" : "Play", {-1, 0}))
        {
            if (playing)
                animationPreview->stop();
            else
                animationPreview->play(playerPath, name);
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(playing ? "Back to the scene as it is" : "Plays it in the canvas (not saved)");
        ImGui::PopID();
    }
    ImGui::EndTable();
}

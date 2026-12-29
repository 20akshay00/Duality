#include "duality/asset_pipeline/scenes/scene_converter.h" // projectVramRecipe
#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/canvas/node2d.h"
#include "duality/nodes/2d/canvas/sprite2d.h"
#include "duality/nodes/3d/node3d.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/platform/platform.h"
#include "duality/render/text/font.h"
#include "editor/canvas/canvas_panel.h"
#include "editor/canvas/preview/canvas_textures.h"
#include "editor/canvas/preview/preview_platform.h"
#include "editor/canvas/preview/preview_scene.h"
#include "editor/canvas/source_tab/source_view.h"
#include "editor/document/open_scenes/scene_document.h"
#include "editor/document/scene_queries/canvas_flags.h"
#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/undo/command_group.h"
#include "editor/document/value_edits/set_canvas_flag_command.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "editor/document/value_edits/set_scene_settings_command.h"
#include "editor/document/value_edits/set_screen_plan_command.h"
#include "editor/project/node_types/picture_node.h"
#include "editor/project/node_types/script_template.h"
#include "editor/widgets/asset_drag.h"
#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/pixel_sampling.h"
#include "editor/widgets/screen_plan_editor.h"
#include "editor/widgets/toolbar_tooltip.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace {

using monitor_style::BOTTOM;
using monitor_style::TOP;

ImVec2 iv(CanvasPoint p) { return {p.x, p.y}; }
CanvasPoint cp(ImVec2 p) { return {p.x, p.y}; }

int textWidth(const Font &font, const char *text)
{
    int pen = 0, right = 0;
    for (const char *p = text; *p; p++)
    {
        const FontGlyph &g = font.glyph(static_cast<unsigned char>(*p));
        right = std::max(right, pen + g.x + int(g.width));
        pen += g.advance;
    }
    return std::max(pen, right);
}

// Tab switches the views. ImGui's keyboard navigation also wants Tab (to move between
// widgets) and takes it once a widget was used; the canvas's widgets aren't tab stops,
// so it's the canvas's whenever the canvas has focus.
bool tabPressed()
{
    const ImGuiIO &io = ImGui::GetIO();
    return ImGui::IsKeyPressed(ImGuiKey_Tab, false) && !io.KeyCtrl && !io.KeyShift && !io.KeyAlt;
}

ImU32 withAlpha(ImU32 colour, int alpha) { return (colour & 0x00FFFFFFu) | (ImU32(alpha) << 24); }

// Where a screen's view is in the world: its camera's, or the layout's place without one.
CanvasPoint viewOrigin(PreviewScene &preview, Engine screen, bool &hasCamera)
{
    const ScreenLayout layout = preview.layout(); // a one-screen scene's world is its own
    const Camera2D *camera = preview.root() ? preview.tree().cameraFor(screen) : nullptr;
    hasCamera = camera != nullptr;
    if (!camera)
        return {0, float(layout.worldTop[int(screen)])};
    const Vector2 o = camera->viewOrigin(screen, layout);
    return {float(o.x.raw()) / 4096.0f, float(o.y.raw()) / 4096.0f};
}

// The engines the scene draws with (both before anything is loaded).
Screens shownEngines(const PreviewScene &preview)
{
    return preview.root() ? preview.tree().drawnScreens() : Screens::Both;
}

const char *const LAYOUT_NAMES[] = {"Both screens", "Top screen", "Bottom screen"};

int layoutIndex(const SceneSettings &s)
{
    return s.layout == SceneLayout::Dual ? 0 : s.screen == Screen::Top ? 1 : 2;
}

// A square button with a UI icon (editor/icons/ui), lit while `on`; flat until hovered; faint
// and inert while not enabled.
bool iconToggle(const char *id, const char *icon, bool on, const char *helpId, bool enabled = true)
{
    const ImGuiStyle &style = ImGui::GetStyle();
    const float h = ImGui::GetFrameHeight(), s = iconSize();
    const float w = std::max(h, s + 2 * style.FramePadding.y);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, {w, h}) && enabled;
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    if (enabled && (on || hovered))
        draw->AddRectFilled(at, {at.x + w, at.y + h},
                            ImGui::GetColorU32(on ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered), style.FrameRounding);
    const ImU32 tint = !enabled ? monitor_style::FAINT
                       : on     ? ImGui::GetColorU32(ImGuiCol_Text)
                       : hovered ? monitor_style::BOTTOM
                                 : monitor_style::MUTED;
    drawIcon(draw, {std::round(at.x + (w - s) / 2), std::round(at.y + (h - s) / 2)}, editorIcons().ui(icon), tint);
    toolbarTooltip(helpId);
    return clicked;
}

void toggleButton(const char *label, bool on, const char *helpId, bool &clicked)
{
    if (on)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    clicked = ImGui::Button(label);
    if (on)
        ImGui::PopStyleColor();
    toolbarTooltip(helpId);
}

} // namespace

void CanvasPanel::cancelDrag(PreviewScene &preview)
{
    for (const Follower &f : followers_)
        f.n2->position = f.startPosition;
    followers_.clear();
    boxing_ = false;
    tool_.cancel();
    gizmos_.cancel();
    view3D_.cancelDrag(preview);
    preview.update();
}

void CanvasPanel::draw(SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
                       const std::vector<std::string> &problems, ImFont *mono, const CanvasAlongside &alongside,
                       const ScreenPlanSpec &projectPlan)
{
    DocumentView &dv = views_[&doc];
    if (!dv.modeChosen && preview.root())
    {
        dv.modeChosen = true;
        if (preview.hasThreeD())
            dv.mode = CanvasMode::ThreeD;
    }
    ImGui::PushItemFlag(ImGuiItemFlags_NoTabStop, true);
    drawViewTabs(dv);
    drawToolbar(dv, doc, alongside, projectPlan);

    if (dv.mode == CanvasMode::Text)
    {
        drawSource(doc.text(), doc.untitled() ? doc.tabName() : "scenes/" + doc.sceneName() + ".scene.json", mono);
        ImGui::PopItemFlag();
        if (panelHasFocus() && !ImGui::GetIO().WantTextInput && tabPressed())
            dv.mode = CanvasMode::World;
        return;
    }

    const CanvasPoint origin = cp(ImGui::GetCursorScreenPos());
    ImVec2 avail = ImGui::GetContentRegionAvail();
    avail.x = std::max(avail.x, 64.0f);
    avail.y = std::max(avail.y, 64.0f);
    const CanvasPoint size{avail.x, avail.y};

    // One item over the whole canvas takes the mouse (all buttons), so dragging here
    // never moves the window, and the canvas counts as hovered / active. (The 3D view's menu
    // buttons sit over it: they take the mouse where they are.)
    if (dv.mode == CanvasMode::ThreeD)
        ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##canvas", avail,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY); // the wheel zooms instead of scrolling the window
    if (dv.mode == CanvasMode::World)
        dropAsset(dv, doc, preview, origin);
    else if (dv.mode == CanvasMode::ThreeD && !dv.throughCamera)
        dropAsset3D(dv, doc, preview, origin, size);

    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(iv(origin), {origin.x + size.x, origin.y + size.y}, true);
    draw->AddRectFilled(iv(origin), {origin.x + size.x, origin.y + size.y}, monitor_style::SUNK);
    beginPixelSampling(draw); // the game's pixels stay sharp when zoomed
    if (dv.mode == CanvasMode::World)
        drawWorld(dv, doc, preview, textures, origin, size);
    else if (dv.mode == CanvasMode::Screens)
        drawScreens(dv, doc, preview, textures, origin, size, alongside);
    else
    {
        if (!dv.orbitFramed && preview.root())
        {
            dv.orbitFramed = true;
            Viewport3D::frame(dv.orbit, preview, nullptr);
        }
        Node *selected = doc.selected >= 0 && preview.root() ? preview.find(doc.selectedPath()) : nullptr;
        hasCursor_ = false;
        View3DTools tools;
        tools.gizmo = tool_.tool != CanvasTool::Select;
        tools.tool = tool_.tool == CanvasTool::Rotate ? Gizmo3DTool::Rotate
                     : tool_.tool == CanvasTool::Scale ? Gizmo3DTool::Scale
                                                       : Gizmo3DTool::Move;
        tools.localAxes = localAxes_;
        tools.snap = snap3D_;
        tools.snap.on = snap_ != ImGui::GetIO().KeyCtrl;
        tools.editable = doc.selected >= 0 && !canvas_flags::locked(doc.file(), doc.selected);
        std::vector<int> followers; // the document's nodes behind tools.followers
        if (preview.root())
        {
            for (int n : doc.alsoSelected)
                if (const Node *node = preview.find(doc.nodePath(n)))
                    tools.alsoSelected.push_back(node);
            for (int n : nodesAlongWithMain(doc))
                if (Node *node = preview.find(doc.nodePath(n)))
                    if (Node3D *n3 = node->as<Node3D>())
                    {
                        tools.followers.push_back(n3);
                        followers.push_back(n);
                    }
        }
        const View3DResult r =
            view3D_.draw(dv.orbit, dv.throughCamera, preview, selected, tools, textures, screens_, origin, size);
        // The drag's changes first: they are the nodes' that were selected while it went on.
        if (r.gizmoFinished && !r.changes.empty() && doc.selected >= 0)
        {
            auto group = std::make_unique<CommandGroup>(r.label);
            group->add(std::make_unique<SetPropertiesCommand>(doc.selected, doc.selectedInner, r.changes, r.label));
            for (size_t i = 0; i < r.followerChanges.size() && i < followers.size(); i++)
                group->add(std::make_unique<SetPropertiesCommand>(followers[i], "", r.followerChanges[i], r.label));
            doc.execute(std::move(group));
        }
        if (r.boxed)
            selectBoxed(doc, preview, *r.boxed, r.adds);
        else if (r.picked)
        {
            // Shift: in or out of the selection (on empty space it starts a box, which adds).
            const int own = r.adds && *r.picked ? ownNodeAt(doc, preview, **r.picked) : -1;
            if (own >= 0)
                doc.toggleSelected(own);
            else if (!r.adds || *r.picked)
                selectFromCanvas(doc, preview, *r.picked);
        }
    }
    endPixelSampling(draw);
    if (dv.mode == CanvasMode::World)
        drawRulers(dv.view, origin, size);
    drawStatus(dv, problems, origin, size);
    draw->PopClipRect();
    ImGui::PopItemFlag();

    handleKeys(dv, doc, preview, size);
}

void CanvasPanel::dropAsset(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint origin)
{
    if (doc.nodeCount() == 0 || !ImGui::BeginDragDropTarget())
        return;
    std::optional<std::string> texture = asset_drag::accept(asset_drag::TEXTURE);
    std::optional<std::string> scene = texture ? std::nullopt : asset_drag::accept(asset_drag::SCENE);
    ImGui::EndDragDropTarget();
    if (!texture && !scene)
        return;
    // Under the selected node (an instance's insides: the instance), else the root; at the
    // drop, in the parent's space, in whole pixels.
    const int parent = std::max(doc.selected, 0);
    const CanvasPoint world = dv.view.toWorld(cp(ImGui::GetMousePos()), origin);
    CanvasPoint local = world;
    if (const Node *n = preview.find(doc.nodePath(parent)))
        if (const Node2D *n2 = n->as<Node2D>())
            local = CanvasTransform::of(*n2).applyInverse(world);
    const OrderedJson position = OrderedJson::array({std::lround(local.x), std::lround(local.y)});
    OrderedJson node;
    if (texture)
    {
        const Texture *art = Texture::find(texture->c_str());
        node = pictureNode(*texture, art);
        node["props"]["position"] = position;
        if (node["type"] == "Background2D") // its position is its corner: the picture's middle goes at the drop
            node["props"]["position"] = OrderedJson::array(
                {std::lround(local.x) - art->width() / 2, std::lround(local.y) - art->height() / 2});
    }
    else
        node = OrderedJson{{"name", assetNodeName(*scene)},
                           {"instance", *scene},
                           {"props", OrderedJson{{"position", position}}}};
    doc.execute(std::make_unique<AddNodeCommand>(parent, std::move(node)));
}

void CanvasPanel::dropAsset3D(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint origin,
                              CanvasPoint size)
{
    if (doc.nodeCount() == 0 || !ImGui::BeginDragDropTarget())
        return;
    std::optional<std::string> scene = asset_drag::accept(asset_drag::MODEL);
    if (!scene)
        scene = asset_drag::accept(asset_drag::SCENE);
    ImGui::EndDragDropTarget();
    if (!scene)
        return;
    Snap3D snap = snap3D_;
    snap.on = snap_ != ImGui::GetIO().KeyCtrl;
    const Vec3f world = view3D_.dropPoint(dv.orbit, origin, size, cp(ImGui::GetMousePos()), snap);
    // Under the selected 3D node of this scene's own (else the root), in its space.
    int parent = 0;
    Vec3f local = world;
    if (doc.selected >= 0 && doc.selectedInner.empty())
        if (const Node *n = preview.find(doc.nodePath(doc.selected)); n && n->as<Node3D>())
            parent = doc.selected;
    if (const Node *n = preview.find(doc.nodePath(parent)))
        if (const Node3D *n3 = n->as<Node3D>())
        {
            const Transform3D &t = n3->globalTransform();
            auto f = [](Vector3 v) { return Vec3f{float(v.x.raw()) / 4096.0f, float(v.y.raw()) / 4096.0f, float(v.z.raw()) / 4096.0f}; };
            local = Affine3f{Matrix3f::fromColumns(f(t.basis.x), f(t.basis.y), f(t.basis.z)), f(t.origin)}.inverseApply(world);
        }
    OrderedJson node{{"name", assetNodeName(*scene)},
                     {"instance", *scene},
                     {"props", OrderedJson{{"position", TransformGizmo3D::positionValue(local)}}}};
    doc.execute(std::make_unique<AddNodeCommand>(parent, std::move(node)));
}

void CanvasPanel::drawSnap3D()
{
    const ImGuiStyle &style = ImGui::GetStyle();
    bool clicked = false;
    toggleButton("Local", localAxes_, "snap.local", clicked);
    if (clicked)
        localAxes_ = !localAxes_;
    ImGui::SameLine(0, editor_metrics::inGroup());
    if (iconToggle("##snap", "snap", snap_, "snap.3d"))
        snap_ = !snap_;
    ImGui::SameLine(0, editor_metrics::inGroup());
    char steps[64];
    std::snprintf(steps, sizeof steps, "%g m  %g\xC2\xB0  %g %%##snapSteps", double(snap3D_.metres),
                  double(snap3D_.degrees), double(snap3D_.scalePercent));
    if (ImGui::Button(steps))
        ImGui::OpenPopup("##snapSteps3D");
    toolbarTooltip("snap.steps");
    if (ImGui::BeginPopup("##snapSteps3D"))
    {
        const float w = ImGui::GetFontSize() * 6 + style.FramePadding.x * 2;
        ImGui::SetNextItemWidth(w);
        if (ImGui::InputFloat("Move (m)", &snap3D_.metres, 0.25f, 1.0f, "%g"))
            snap3D_.metres = std::clamp(snap3D_.metres, 0.001f, 100.0f);
        ImGui::SetNextItemWidth(w);
        if (ImGui::InputFloat("Rotate (degrees)", &snap3D_.degrees, 5.0f, 15.0f, "%g"))
            snap3D_.degrees = std::clamp(snap3D_.degrees, 0.1f, 180.0f);
        ImGui::SetNextItemWidth(w);
        if (ImGui::InputFloat("Scale (%)", &snap3D_.scalePercent, 5.0f, 10.0f, "%g"))
            snap3D_.scalePercent = std::clamp(snap3D_.scalePercent, 1.0f, 100.0f);
        if (ImGui::Button("Godot's (1 m, 15, 10 %)"))
            snap3D_ = Snap3D{};
        ImGui::EndPopup();
    }
}

void CanvasPanel::drawViewTabs(DocumentView &dv)
{
    static const struct
    {
        const char *label, *helpId;
        CanvasMode mode;
    } VIEWS[] = {{"World", "view.world", CanvasMode::World},
                 {"Screens", "view.screens", CanvasMode::Screens},
                 {"3D", "view.3d", CanvasMode::ThreeD},
                 {"Source", "view.source", CanvasMode::Text}};
    if (!ImGui::BeginTabBar("##views", ImGuiTabBarFlags_FittingPolicyShrink))
        return;
    // A mode set elsewhere is asked for (SetSelected) until the bar shows it; meanwhile the bar's
    // old tab is not a click.
    const bool asking = dv.mode != dv.tabShown;
    CanvasMode shown = dv.tabShown;
    for (const auto &v : VIEWS)
    {
        const ImGuiTabItemFlags flags = asking && v.mode == dv.mode ? ImGuiTabItemFlags_SetSelected : 0;
        const bool open = ImGui::BeginTabItem(v.label, nullptr, flags);
        toolbarTooltip(v.helpId, ImGuiHoveredFlags_DelayShort);
        if (open)
        {
            shown = v.mode;
            ImGui::EndTabItem();
        }
    }
    ImGui::EndTabBar();
    if (!asking && shown != dv.tabShown)
        dv.mode = shown; // a click on a tab
    dv.tabShown = shown;
}

void CanvasPanel::drawToolbar(DocumentView &dv, SceneDocument &doc, const CanvasAlongside &alongside,
                              const ScreenPlanSpec &projectPlan)
{
    // Only what the view uses: World has the tools, Lock / Group, the Scene menu and snapping;
    // Screens only what is beside a one-screen scene; 3D the same as World, with its own snapping;
    // Source has no bar. Each group's width is measured first: a group that doesn't fit the line starts the next one, so the bar fits a
    // narrow canvas. Snapping keeps to the right edge.
    if (dv.mode == CanvasMode::Text)
        return;
    const ImGuiStyle &style = ImGui::GetStyle();
    const float startX = ImGui::GetCursorPosX(), endX = startX + ImGui::GetContentRegionAvail().x;
    auto buttonWidth = [&](const char *label) { return ImGui::CalcTextSize(label).x + style.FramePadding.x * 2; };
    const float iconWidth = std::max(ImGui::GetFrameHeight(), iconSize() + 2 * style.FramePadding.y);
    bool firstGroup = true;
    float lineEnd = startX;
    // Puts the cursor where a group `width` wide goes: after the last, or against the right edge.
    auto placeGroup = [&](float width, bool right)
    {
        const float gap = right ? editor_metrics::betweenSections() : editor_metrics::betweenGroups();
        float x = right ? std::max(endX - width, lineEnd + gap) : lineEnd + gap;
        if (firstGroup)
            x = right ? std::max(endX - width, startX) : startX;
        else if (x + width > endX)
        {
            ImGui::NewLine();
            x = right ? std::max(endX - width, startX) : startX;
        }
        else
            ImGui::SameLine();
        ImGui::SetCursorPosX(x);
        firstGroup = false;
    };
    auto endGroup = [&]
    {
        ImGui::SameLine(0, 0);
        lineEnd = ImGui::GetCursorPosX();
    };

    // The language the preview shows, when the game has strings.csv.
    auto languageGroup = [&]
    {
        if (languages_.empty())
            return;
        placeGroup(ImGui::GetFontSize() * 4, false);
        drawLanguage();
        endGroup();
    };

    // Screens only looks: with a one-screen scene, what is beside it, and the language; otherwise no bar.
    if (dv.mode == CanvasMode::Screens)
    {
        if (SetSceneSettingsCommand::read(doc.file()).layout == SceneLayout::Single)
        {
            placeGroup(ImGui::CalcTextSize("Beside:").x + editor_metrics::inGroup() + ImGui::GetFontSize() * 7, false);
            drawBeside(doc, alongside);
            endGroup();
        }
        languageGroup();
        return;
    }

    // The transform tools, a separator, then Lock and Group.
    const float separatorWidth = 2 * editor_metrics::betweenGroups() + 1;
    placeGroup(4 * iconWidth + 3 * editor_metrics::joined() + separatorWidth + 2 * iconWidth + editor_metrics::joined(),
               false);
    {
        static const struct
        {
            const char *id, *icon, *helpId;
            CanvasTool tool;
        } TOOLS[] = {{"##select", "tool_select", "tool.select", CanvasTool::Select},
                     {"##move", "tool_move", "tool.move", CanvasTool::Move},
                     {"##rotate", "tool_rotate", "tool.rotate", CanvasTool::Rotate},
                     {"##scale", "tool_scale", "tool.scale", CanvasTool::Scale}};
        for (const auto &t : TOOLS)
        {
            if (&t != &TOOLS[0])
                ImGui::SameLine(0, editor_metrics::joined());
            if (iconToggle(t.id, t.icon, tool_.tool == t.tool, t.helpId))
                tool_.tool = t.tool;
        }
        // A one-pixel line, the bar's height, between the tools and the flags.
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetFrameHeight();
        ImGui::Dummy({1, h});
        ImGui::GetWindowDrawList()->AddLine({at.x + 0.5f, at.y + 2}, {at.x + 0.5f, at.y + h - 2}, monitor_style::FAINT);
        ImGui::SameLine(0, editor_metrics::betweenGroups());
    }
    // Lock and group the selected nodes of this scene (lit: all of them are).
    {
        const std::vector<int> own = doc.selected >= 0 && doc.selectedInner.empty() ? doc.selection() : std::vector<int>();
        static const struct
        {
            const char *id, *icon, *helpId;
            CanvasFlag flag;
        } FLAGS[] = {{"##lock", "lock", "flag.lock", CanvasFlag::Locked},
                     {"##group", "group", "flag.group", CanvasFlag::Grouped}};
        for (const auto &f : FLAGS)
        {
            bool all = !own.empty();
            for (int n : own)
                all = all && canvas_flags::has(doc.file(), n, f.flag);
            if (&f != &FLAGS[0])
                ImGui::SameLine(0, editor_metrics::joined());
            if (iconToggle(f.id, f.icon, all, f.helpId, !own.empty()))
            {
                std::vector<int> change;
                for (int n : own)
                    if (canvas_flags::has(doc.file(), n, f.flag) == all)
                        change.push_back(n);
                doc.execute(std::make_unique<SetCanvasFlagCommand>(std::move(change), f.flag, !all));
            }
        }
    }
    endGroup();

    // The scene's layout and plan: the world view draws with them, and in 3D the layout picks the
    // screen the 3D picture goes to (the main engine's), though the editor's camera ignores it.
    placeGroup(buttonWidth(sceneMenuLabel(doc).c_str()), false);
    drawSceneMenu(doc, projectPlan);
    endGroup();
    languageGroup();

    if (dv.mode == CanvasMode::ThreeD)
    {
        char steps[64];
        std::snprintf(steps, sizeof steps, "%g m  %g\xC2\xB0  %g %%", double(snap3D_.metres), double(snap3D_.degrees),
                      double(snap3D_.scalePercent));
        placeGroup(buttonWidth("Local") + 2 * editor_metrics::inGroup() + iconWidth + buttonWidth(steps), true);
        drawSnap3D();
        return;
    }

    // Snapping, against the right edge: the toggle and the grid's size.
    const float gridWidth = ImGui::GetFontSize() * 5;
    placeGroup(iconWidth + editor_metrics::inGroup() + gridWidth, true);
    if (iconToggle("##snap", "snap", snap_, "snap.2d"))
        snap_ = !snap_;
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::SetNextItemWidth(gridWidth);
    if (ImGui::InputInt("##grid", &grid_, 1, 8))
        grid_ = std::clamp(grid_, 1, 256);
    toolbarTooltip("snap.grid");
}

// The scene's layout ("Both screens"): what the world view changes with. The plan in effect is
// shown only in the popup.
std::string CanvasPanel::sceneMenuLabel(const SceneDocument &doc)
{
    return LAYOUT_NAMES[layoutIndex(SetSceneSettingsCommand::read(doc.file()))];
}

// The layout (the file's "layout" and "screen") and the screen plan (platform/screen_plan.h):
// the project's, shown read-only, or one of the scene's own, edited here.
void CanvasPanel::drawSceneMenu(SceneDocument &doc, const ScreenPlanSpec &projectPlan)
{
    const std::optional<ScreenPlanSpec> own = SetScreenPlanCommand::read(doc.file());
    const std::string label = sceneMenuLabel(doc) + "##scene";
    if (ImGui::Button(label.c_str()))
    {
        planDraft_ = own ? *own : projectPlan; // a new plan of its own starts as the project's
        ImGui::OpenPopup("##scenePopup");
    }
    toolbarTooltip("scene", ImGuiHoveredFlags_DelayShort);
    if (!ImGui::BeginPopup("##scenePopup"))
        return;

    const SceneSettings settings = SetSceneSettingsCommand::read(doc.file());
    const int current = layoutIndex(settings);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "Layout");
    for (int i = 0; i < 3; i++)
        if (ImGui::RadioButton(LAYOUT_NAMES[i], i == current) && i != current)
        {
            SceneSettings s;
            s.layout = i == 0 ? SceneLayout::Dual : SceneLayout::Single;
            s.screen = i == 2 ? Screen::Bottom : Screen::Top;
            doc.execute(std::make_unique<SetSceneSettingsCommand>(s));
        }
    ImGui::TextDisabled("Both screens: one world over the two (the bottom at y 256). One screen: its\n"
                        "own world from (0, 0), the other screen's scene runs on.");

    ImGui::Separator();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "Screen plan");
    if (ImGui::RadioButton("Use the project's plan", !own) && own)
        doc.execute(std::make_unique<SetScreenPlanCommand>(std::nullopt));
    if (ImGui::RadioButton("This scene's own plan", own.has_value()) && !own)
        doc.execute(std::make_unique<SetScreenPlanCommand>(planDraft_));
    if (own)
    {
        // Checked with the scene's recipe: its own "vramRecipe", or the project's.
        VramRecipe recipe = projectVramRecipe();
        std::string problem;
        if (doc.file().settings.contains("vramRecipe") &&
            !parseVramRecipe(doc.file().settings.at("vramRecipe"), recipe, problem))
            recipe = projectVramRecipe(); // the converter reports it
        if (drawScreenPlanEditor(planDraft_, recipe, problem) && problem.empty())
            doc.execute(std::make_unique<SetScreenPlanCommand>(planDraft_));
    }
    else
    {
        // The project's, read-only: it is changed in Project settings.
        ScreenPlanSpec shown = projectPlan;
        std::string problem;
        ImGui::BeginDisabled();
        drawScreenPlanEditor(shown, projectVramRecipe(), problem);
        ImGui::EndDisabled();
        ImGui::TextDisabled("The project's plan is changed in Project settings.");
    }
    ImGui::EndPopup();
}

void CanvasPanel::drawBeside(SceneDocument &doc, const CanvasAlongside &alongside)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "Beside:");
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
    if (ImGui::BeginCombo("##alongside", alongside.chosen.empty() ? "nothing" : alongside.chosen.c_str()))
    {
        if (ImGui::Selectable("nothing", alongside.chosen.empty()))
            alongsideChoice_ = "";
        for (const std::string &name : alongside.choices)
            if (name != doc.sceneName() && ImGui::Selectable(name.c_str(), name == alongside.chosen))
                alongsideChoice_ = name;
        ImGui::EndCombo();
    }
    toolbarTooltip("beside", ImGuiHoveredFlags_DelayShort);
}

// The preview's language (the game's strings.csv): preview only, never the game's.
void CanvasPanel::drawLanguage()
{
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
    if (ImGui::BeginCombo("##language", language_.c_str()))
    {
        for (const std::string &code : languages_)
            if (ImGui::Selectable(code.c_str(), code == language_))
                languageChoice_ = code;
        ImGui::EndCombo();
    }
    toolbarTooltip("language", ImGuiHoveredFlags_DelayShort);
}

void CanvasPanel::drawWorld(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
                            CanvasPoint origin, CanvasPoint size)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    CanvasView &view = dv.view;
    ImGuiIO &io = ImGui::GetIO();

    items_.collect(preview.root(), textWidth);

    // First sight of this scene: both screens' views, whole.
    const Screens shown = shownEngines(preview);
    if (!view.framed)
    {
        bool cam;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int s = 0; s < ENGINE_COUNT; s++)
            if (includes(shown, Engine(s)))
            {
                const CanvasPoint o = viewOrigin(preview, Engine(s), cam);
                x0 = std::min(x0, o.x), y0 = std::min(y0, o.y);
                x1 = std::max(x1, o.x + 256), y1 = std::max(y1, o.y + 192);
            }
        view.frame(x0 - 16, y0 - 16, x1 + 16, y1 + 16, size.x, size.y);
    }

    // The grid: tiles (8 px) when they're far enough apart to see, and every 64 px.
    const CanvasPoint w0 = view.toWorld(origin, origin), w1 = view.toWorld({origin.x + size.x, origin.y + size.y}, origin);
    for (int step : {8, 64})
    {
        if (step * view.zoom() < 6)
            continue;
        const ImU32 c = withAlpha(monitor_style::LINE, step == 8 ? 110 : 255);
        for (float x = std::floor(w0.x / float(step)) * float(step); x <= w1.x; x += float(step))
        {
            const float sx = view.toScreen({x, 0}, origin).x;
            draw->AddLine({sx, origin.y}, {sx, origin.y + size.y}, c);
        }
        for (float y = std::floor(w0.y / float(step)) * float(step); y <= w1.y; y += float(step))
        {
            const float sy = view.toScreen({0, y}, origin).y;
            draw->AddLine({origin.x, sy}, {origin.x + size.x, sy}, c);
        }
    }
    const CanvasPoint zero = view.toScreen({0, 0}, origin);
    draw->AddLine({zero.x, origin.y}, {zero.x, origin.y + size.y}, monitor_style::FAINT);
    draw->AddLine({origin.x, zero.y}, {origin.x + size.x, zero.y}, monitor_style::FAINT);

    // The scene.
    for (const CanvasItem &item : items_.items())
    {
        CanvasPoint q[4];
        for (int i = 0; i < 4; i++)
            q[i] = view.toScreen(item.corners[i], origin);
        SDL_Texture *texture = nullptr;
        switch (item.kind)
        {
        case CanvasItemKind::Sprite:
        case CanvasItemKind::Background:
            texture = textures.frame(*item.texture, item.frame, preview_platform::sharedPalette());
            break;
        case CanvasItemKind::TileLayer:
            texture = textures.tileMap(*item.map);
            break;
        case CanvasItemKind::Label:
        {
            int w, h;
            texture = textures.text(*item.font, item.text.c_str(), item.ink, item.edge, w, h);
            break;
        }
        case CanvasItemKind::Marker:
        {
            const CanvasPoint c{(q[0].x + q[2].x) / 2, (q[0].y + q[2].y) / 2};
            const float e = float(item.extents) * view.zoom();
            draw->AddLine({c.x - e, c.y}, {c.x + e, c.y}, monitor_style::WARN, 1.5f);
            draw->AddLine({c.x, c.y - e}, {c.x, c.y + e}, monitor_style::WARN, 1.5f);
            break;
        }
        }
        if (texture)
            draw->AddImageQuad(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(texture))), iv(q[0]), iv(q[1]),
                               iv(q[2]), iv(q[3]));
    }

    // The screens' views: where the DS shows, as the scene starts (a one-screen scene: its own).
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        if (!includes(shown, Engine(s)))
            continue;
        bool hasCamera;
        const CanvasPoint o = viewOrigin(preview, Engine(s), hasCamera);
        const CanvasPoint a = view.toScreen(o, origin), b = view.toScreen({o.x + 256, o.y + 192}, origin);
        const ImU32 c = monitor_style::screenColour(s);
        draw->AddRect(iv(a), iv(b), hasCamera ? c : withAlpha(c, 140), 0, 0, hasCamera ? 2.0f : 1.0f);
        // The label is part of the world: 9 pixels tall in it, scaled with the zoom (left out
        // when too small to read).
        const float labelSize = std::min(9.0f * view.zoom(), 160.0f);
        if (labelSize >= 6)
            draw->AddText(ImGui::GetFont(), labelSize, {a.x + 2 * view.zoom(), a.y + 1 * view.zoom()},
                          withAlpha(c, 220), s == 0 ? "top" : "bottom");
    }

    // The mouse.
    const bool hovered = ImGui::IsItemHovered();
    const CanvasPoint mouse = cp(io.MousePos);
    const CanvasPoint world = view.toWorld(mouse, origin);
    hasCursor_ = hovered;
    cursor_ = world;

    Node *selectedNode = preview.root() && doc.selected >= 0 ? preview.find(doc.selectedPath()) : nullptr;
    // A locked node (selected in the tree) shows as selected, without handles: the canvas doesn't move it.
    const bool selectedLocked = doc.selected >= 0 && canvas_flags::locked(doc.file(), doc.selected);
    Node2D *selected = selectedNode && !selectedLocked ? selectedNode->as<Node2D>() : nullptr;
    const bool busy = tool_.dragging() || gizmos_.dragging();
    const GizmoCanvas gc{draw, &view, origin};
    Gizmo *selectedGizmo = selectedNode && !selectedLocked ? gizmos_.find(*selectedNode) : nullptr;
    const int gizmoHandle = selectedGizmo && hovered && !busy ? selectedGizmo->handleAt(gc, *selectedNode, mouse) : -1;
    const TransformHandle overHandle = selected && hovered && !busy && gizmoHandle < 0
                                           ? tool_.handleAt(*selected, view, origin, mouse)
                                           : TransformHandle::None;
    // What a click would select: an image, else a shape (a body with no sprite); locked ones are
    // passed over, to what's behind them.
    auto pickAt = [&](CanvasPoint w) -> Node * {
        for (Node *n : items_.pickAll(w))
            if (!lockedOnCanvas(doc, preview, *n))
                return n;
        Node *shape = gizmos_.pick(preview.root(), w);
        return shape && !lockedOnCanvas(doc, preview, *shape) ? shape : nullptr;
    };
    Node *underMouse =
        hovered && !busy && overHandle == TransformHandle::None && gizmoHandle < 0 ? pickAt(world) : nullptr;

    // Hover (cyan) and selection (pink) outlines.
    auto outline = [&](const Node &node, ImU32 colour, float thickness) {
        CanvasPoint mn, mx;
        if (items_.bounds(node, mn, mx))
            draw->AddRect(iv(view.toScreen(mn, origin)), iv(view.toScreen(mx, origin)), colour, 0, 0, thickness);
    };
    if (underMouse)
    {
        // Show what a click would select (the instance, for a part of one).
        if (Node *target = preview.find(clickTarget(doc, preview, *underMouse)))
            outline(*target, BOTTOM, 1.0f);
    }
    if (preview.root() && doc.selected >= 0)
        if (Node *n = preview.find(doc.selectedPath()))
        {
            outline(*n, TOP, 2.0f);
            if (const Node2D *n2 = n->as<Node2D>())
            {
                const CanvasTransform t = CanvasTransform::of(*n2);
                const CanvasPoint o = view.toScreen({t.x, t.y}, origin);
                draw->AddCircleFilled(iv(o), 3.5f, TOP);
            }
        }
    if (preview.root())
        for (int other : doc.alsoSelected)
            if (Node *n = preview.find(doc.nodePath(other)))
                outline(*n, TOP, 1.0f);
    gizmos_.drawAll(gc, preview.root(), selectedNode, gizmos_.dragging() ? gizmos_.handle() : gizmoHandle);
    if (underMouse && underMouse != selectedNode && gizmos_.find(*underMouse))
        gizmos_.find(*underMouse)->draw(gc, *underMouse, true, -1); // hovering a shape: shown bright
    if (selected && !gizmos_.dragging())
        tool_.drawHandles(draw, *selected, view, origin, overHandle);

    // Pan: the middle mouse, or Space and the left one.
    const bool spaceHeld = ImGui::IsKeyDown(ImGuiKey_Space) && (hovered || panning_);
    if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || (spaceHeld && ImGui::IsMouseClicked(0))))
        panning_ = true;
    if (panning_)
    {
        view.pan(io.MouseDelta.x, io.MouseDelta.y);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(0))
            panning_ = false;
        return;
    }
    // Zoom toward the cursor.
    if (hovered && io.MouseWheel != 0)
        view.zoomAt(mouse, origin, std::pow(1.25f, io.MouseWheel));

    // A right-click on a handle: the gizmo's (a polygon point removed).
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !busy && gizmoHandle >= 0)
        applyGizmoEdit(doc, selectedGizmo->removeHandle(*selectedNode, gizmoHandle));

    // A gizmo handle: start its drag. Ctrl+click: the gizmo's (a polygon point added).
    if (hovered && ImGui::IsMouseClicked(0) && !busy && gizmoHandle >= 0)
    {
        gizmos_.begin(*selectedNode, gizmoHandle);
        dragOwner_ = doc.selected;
        dragInner_ = doc.selectedInner;
        dragFrom_ = mouse;
        dragMoved_ = false;
        return;
    }
    if (hovered && ImGui::IsMouseClicked(0) && !busy && io.KeyCtrl && selectedGizmo)
    {
        const GizmoEdit edit = selectedGizmo->addAt(*selectedNode, world);
        if (edit.handled)
        {
            applyGizmoEdit(doc, edit);
            return;
        }
    }
    if (gizmos_.dragging())
    {
        if (!dragMoved_ && std::hypot(mouse.x - dragFrom_.x, mouse.y - dragFrom_.y) >= 3.0f)
            dragMoved_ = true;
        if (!ImGui::IsMouseDown(0))
            commitGizmoDrag(doc);
        else if (dragMoved_)
        {
            gizmos_.drag(world, snap_ != io.KeyCtrl ? grid_ : 0);
            preview.update();
        }
        return;
    }

    // A selection box being dragged out.
    if (boxing_)
    {
        const CanvasPoint a = view.toScreen(boxFrom_, origin);
        draw->AddRectFilled(iv(a), iv(mouse), withAlpha(BOTTOM, 40));
        draw->AddRect(iv(a), iv(mouse), BOTTOM);
        if (!ImGui::IsMouseDown(0))
        {
            finishBox(doc, preview, world);
            boxing_ = false;
        }
        return;
    }

    // Select (Shift: in or out of the selection; empty space: a box), and start a drag.
    if (hovered && ImGui::IsMouseClicked(0) && !tool_.dragging())
    {
        Node *hit = nullptr;
        if (selected && overHandle != TransformHandle::None)
            tool_.begin(*selected, overHandle, world);
        else if ((hit = pickAt(world)) == nullptr && (tool_.tool == CanvasTool::Select || io.KeyShift))
        {
            boxing_ = true;
            boxAdds_ = io.KeyShift;
            boxFrom_ = world;
            if (!boxAdds_)
                selectFromCanvas(doc, preview, nullptr);
            return;
        }
        else if (io.KeyAlt && hit)
        {
            // Click-cycling: the next thing under the cursor, front to back, so a covered
            // node can be picked. What a click would select, each once.
            std::vector<std::string> under;
            std::vector<Node *> nodes = items_.pickAll(world);
            if (Node *shape = gizmos_.pick(preview.root(), world))
                nodes.push_back(shape);
            for (Node *n : nodes)
            {
                if (lockedOnCanvas(doc, preview, *n))
                    continue;
                const std::string path = clickTarget(doc, preview, *n);
                if (std::find(under.begin(), under.end(), path) == under.end())
                    under.push_back(path);
            }
            const std::string now = doc.selected >= 0 ? doc.selectedPath() : std::string("\x01");
            auto at = std::find(under.begin(), under.end(), now);
            const size_t next = at == under.end() ? 0 : (size_t(at - under.begin()) + 1) % under.size();
            std::string inner;
            const int owner = doc.ownerOf(under[next], inner);
            if (owner >= 0)
                doc.select(owner, inner);
            notify((under[next].empty() ? doc.nodeName(0) : under[next]) + "  (" + std::to_string(next + 1) + " of " +
                   std::to_string(under.size()) + " here; Alt+click again for the next)");
        }
        else if (io.KeyShift)
        {
            const int own = ownNodeAt(doc, preview, *hit);
            if (own >= 0)
                doc.toggleSelected(own);
            else
                selectFromCanvas(doc, preview, hit);
        }
        else
        {
            // A click on one of several selected keeps them (to move them all).
            const int own = hit ? ownNodeAt(doc, preview, *hit) : -1;
            if (own < 0 || !doc.isSelected(own) || doc.alsoSelected.empty())
                selectFromCanvas(doc, preview, hit);
            Node *now = doc.selected >= 0 && !canvas_flags::locked(doc.file(), doc.selected)
                            ? preview.find(doc.selectedPath())
                            : nullptr;
            Node2D *n2 = now ? now->as<Node2D>() : nullptr;
            if (n2 && hit && (tool_.tool == CanvasTool::Select || tool_.tool == CanvasTool::Move))
                tool_.begin(*n2, TransformHandle::Body, world);
        }
        if (tool_.dragging())
        {
            dragOwner_ = doc.selected;
            dragInner_ = doc.selectedInner;
            dragFrom_ = mouse;
            dragMoved_ = false;
            const bool moving = overHandle == TransformHandle::None || overHandle == TransformHandle::Body ||
                                overHandle == TransformHandle::MoveX || overHandle == TransformHandle::MoveY;
            followers_.clear();
            if (moving)
                startFollowers(doc, preview);
        }
    }
    if (tool_.dragging())
    {
        // A click is not a move: nothing changes (not even snapping) until the mouse has
        // gone a few pixels.
        if (!dragMoved_ && std::hypot(mouse.x - dragFrom_.x, mouse.y - dragFrom_.y) >= 3.0f)
            dragMoved_ = true;
        if (!ImGui::IsMouseDown(0))
            commitDrag(doc);
        else if (dragMoved_)
        {
            const bool useGrid = snap_ != io.KeyCtrl;
            tool_.drag(world, useGrid ? grid_ : 0, io.KeyShift);
            moveFollowers();
            preview.update();
        }
    }
}

void CanvasPanel::drawScreens(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasTextures &textures,
                              CanvasPoint origin, CanvasPoint size, const CanvasAlongside &alongside)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    constexpr int W = DisplayEmulator::WIDTH, H = DisplayEmulator::HEIGHT;
    const ScreenLayout &layout = platform::screenLayout();
    const int gap = layout.worldTop[1] - layout.worldTop[0] - H;
    const bool redrawn = screens_.render(preview, alongside.preview);
    const Screens shown = shownEngines(preview);

    // Whole scales only, so pixels stay square and sharp: the largest that fits, unless
    // zoomed. Centred, then moved by the pan.
    const int fit = std::max(1, int(std::min(size.x / W, size.y / float(2 * H + gap))));
    auto place = [&](int scale, float &left, float &top) {
        left = origin.x + std::floor((size.x - float(W * scale)) / 2) + dv.screensPan.x;
        top = origin.y + std::floor((size.y - float((2 * H + gap) * scale)) / 2) + dv.screensPan.y;
    };
    int scale = dv.screensScale > 0 ? dv.screensScale : fit;
    float left, top;
    place(scale, left, top);
    const ImGuiIO &io = ImGui::GetIO();
    if (ImGui::IsItemHovered() && io.MouseWheel != 0)
    {
        // The pixel under the mouse stays under it.
        const int next = std::clamp(scale + (io.MouseWheel > 0 ? 1 : -1), 1, 16);
        const float ux = (io.MousePos.x - left) / float(scale), uy = (io.MousePos.y - top) / float(scale);
        float nl, nt;
        dv.screensPan = {0, 0};
        place(next, nl, nt);
        dv.screensPan = {std::round(io.MousePos.x - ux * float(next) - nl), std::round(io.MousePos.y - uy * float(next) - nt)};
        dv.screensScale = scale = next;
        place(scale, left, top);
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0))
    {
        dv.screensPan.x += io.MouseDelta.x;
        dv.screensPan.y += io.MouseDelta.y;
        place(scale, left, top);
    }
    CanvasPoint corner[ENGINE_COUNT];
    for (int s = 0; s < ENGINE_COUNT; s++)
    {
        corner[s] = {left, top + float(s * (H + gap) * scale)};
        SDL_Texture *t = textures.screen(s, screens_.pixels(s), W, H, redrawn);
        const ImVec2 a = iv(corner[s]), b{a.x + float(W * scale), a.y + float(H * scale)};
        if (t)
            draw->AddImage(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))), a, b);
        draw->AddRect({a.x - 1, a.y - 1}, {b.x + 1, b.y + 1}, withAlpha(monitor_style::screenColour(s), 160));
        if (!includes(shown, Engine(s)) && alongside.preview && alongside.preview->root())
            draw->AddText({a.x + 4, a.y + 2}, withAlpha(monitor_style::INK, 200),
                          (alongside.chosen + " (beside, for reference)").c_str());
    }

    // Which sprite is under the mouse: the first OAM entry there (entry 0 is in front).
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 m = ImGui::GetIO().MousePos;
    Node *under = nullptr;
    hasCursor_ = false;
    for (int s = 0; s < ENGINE_COUNT && hovered; s++)
    {
        const float px = (m.x - corner[s].x) / float(scale), py = (m.y - corner[s].y) / float(scale);
        if (px < 0 || py < 0 || px >= W || py >= H)
            continue;
        bool cam;
        const CanvasPoint o = viewOrigin(preview, Engine(s), cam);
        hasCursor_ = true;
        cursor_ = {o.x + std::floor(px), o.y + std::floor(py)};
        const ScreenState &state = preview.display()[Engine(s)];
        if (!includes(shown, Engine(s)))
            continue; // the scene beside this one: not selectable
        for (int i = 0; i < state.spriteCount && !under; i++)
        {
            const OamEntry &e = state.sprites[i];
            const int k = e.doubleSize ? 2 : 1;
            if (px >= e.x && py >= e.y && px < e.x + e.width * k && py < e.y + e.height * k)
                under = const_cast<Node2D *>(preview.owners().entries[s][i].node);
        }
    }
    if (hovered && ImGui::IsMouseClicked(0))
        selectFromCanvas(doc, preview, under);

    // The selection, where it shows on each screen.
    if (preview.root() && doc.selected >= 0)
        if (Node *n = preview.find(doc.selectedPath()))
        {
            items_.collect(preview.root(), textWidth);
            CanvasPoint mn, mx;
            if (items_.bounds(*n, mn, mx))
                for (int s = 0; s < ENGINE_COUNT; s++)
                {
                    if (!includes(shown, Engine(s)))
                        continue;
                    bool cam;
                    const CanvasPoint o = viewOrigin(preview, Engine(s), cam);
                    draw->PushClipRect(iv(corner[s]), {corner[s].x + float(W * scale), corner[s].y + float(H * scale)},
                                       true);
                    draw->AddRect({corner[s].x + (mn.x - o.x) * float(scale), corner[s].y + (mn.y - o.y) * float(scale)},
                                  {corner[s].x + (mx.x - o.x) * float(scale), corner[s].y + (mx.y - o.y) * float(scale)},
                                  TOP, 0, 0, 2.0f);
                    draw->PopClipRect();
                }
        }
}

std::string CanvasPanel::clickTarget(const SceneDocument &doc, const PreviewScene &preview, const Node &node)
{
    // The outermost instance the node is part of that isn't "editable" (its insides are
    // one node, as in Godot), else the node. Only this scene's own instances can be
    // editable; one nested in another is one node.
    const std::string path = PreviewScene::pathOf(node, *preview.root());
    std::vector<std::string> roots;
    for (const std::string &r : preview.instanceRoots())
        if (path == r || path.compare(0, r.size() + 1, r + "/") == 0)
            roots.push_back(r);
    std::sort(roots.begin(), roots.end(), [](const std::string &a, const std::string &b) { return a.size() < b.size(); });
    std::string target = path;
    for (const std::string &r : roots)
    {
        const int own = doc.nodeAtPath(r);
        if (own < 0 || !doc.node(own).value("editable", false) || path == r)
        {
            target = r;
            break;
        }
    }
    // Inside a group: the outermost grouped node of this scene above it (canvas_flags).
    std::string inner;
    const int own = doc.ownerOf(target, inner);
    if (own < 0)
        return target;
    const int group = canvas_flags::groupOf(doc.file(), own);
    if (group != own || (!inner.empty() && canvas_flags::has(doc.file(), own, CanvasFlag::Grouped)))
        return doc.nodePath(group);
    return target;
}

bool CanvasPanel::lockedOnCanvas(const SceneDocument &doc, const PreviewScene &preview, const Node &node)
{
    std::string inner;
    const int own = doc.ownerOf(clickTarget(doc, preview, node), inner);
    return own >= 0 && canvas_flags::locked(doc.file(), own);
}

void CanvasPanel::selectFromCanvas(SceneDocument &doc, PreviewScene &preview, Node *node)
{
    if (!node || !preview.root())
    {
        doc.select(-1);
        return;
    }
    std::string inner;
    const int owner = doc.ownerOf(clickTarget(doc, preview, *node), inner);
    if (owner >= 0)
        doc.select(owner, inner);
}

void CanvasPanel::commitDrag(SceneDocument &doc)
{
    std::string label;
    OrderedJson values = tool_.finish(label);
    auto group = std::make_unique<CommandGroup>(label);
    if (!values.empty() && dragOwner_ >= 0 && dragOwner_ < doc.nodeCount())
    {
        group->add(std::make_unique<SetPropertiesCommand>(dragOwner_, dragInner_, std::move(values), label));
        for (const Follower &f : followers_)
            if (f.node < doc.nodeCount() && f.n2->position != f.startPosition)
                group->add(std::make_unique<SetPropertiesCommand>(
                    f.node, "", OrderedJson{{"position", TransformTool::positionValue(f.n2->position)}}, label));
    }
    if (group->size() > 0)
        doc.execute(std::move(group));
    followers_.clear();
    dragOwner_ = -1;
}

int CanvasPanel::ownNodeAt(const SceneDocument &doc, const PreviewScene &preview, const Node &node)
{
    std::string inner;
    const int owner = doc.ownerOf(clickTarget(doc, preview, node), inner);
    return inner.empty() ? owner : -1;
}

std::vector<int> CanvasPanel::nodesAlongWithMain(const SceneDocument &doc)
{
    std::vector<int> along;
    if (!doc.selectedInner.empty() || doc.alsoSelected.empty())
        return along;
    const std::vector<int> outer = scene_paths::outermost(doc.file(), doc.selection());
    if (std::find(outer.begin(), outer.end(), doc.selected) == outer.end())
        return along;
    for (int n : outer)
        if (n != doc.selected && !canvas_flags::locked(doc.file(), n))
            along.push_back(n);
    return along;
}

void CanvasPanel::startFollowers(SceneDocument &doc, PreviewScene &preview)
{
    Node2D *main = tool_.node();
    mainParent_ = CanvasTransform::parentOf(*main);
    mainStart_ = main->position;
    for (int n : nodesAlongWithMain(doc))
    {
        Node *node = preview.find(doc.nodePath(n));
        Node2D *n2 = node ? node->as<Node2D>() : nullptr;
        if (!n2)
            continue;
        const CanvasTransform g = CanvasTransform::of(*n2);
        followers_.push_back({n, n2, n2->position, {g.x, g.y}, CanvasTransform::parentOf(*n2)});
    }
}

void CanvasPanel::moveFollowers()
{
    // The main node's move in the world; the others move as much (to whole pixels).
    auto toPoint = [](Vector2 v) { return CanvasPoint{float(v.x.raw()) / 4096.0f, float(v.y.raw()) / 4096.0f}; };
    const CanvasPoint a = mainParent_.apply(toPoint(mainStart_)), b = mainParent_.apply(toPoint(tool_.node()->position));
    for (Follower &f : followers_)
    {
        const CanvasPoint local = f.parent.applyInverse({f.startGlobal.x + b.x - a.x, f.startGlobal.y + b.y - a.y});
        f.n2->position = {canvas_snap::toPixel(local.x), canvas_snap::toPixel(local.y)};
    }
}

void CanvasPanel::drawRulers(const CanvasView &view, CanvasPoint origin, CanvasPoint size)
{
    namespace ms = monitor_style;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float t = std::round(ImGui::GetFontSize() * 0.8f) + 4; // the rulers' thickness
    const float zoom = view.zoom();
    ImFont *font = ImGui::GetFont();
    const float fontSize = ImGui::GetFontSize() * 0.75f;
    const CanvasPoint w0 = view.toWorld(origin, origin), w1 = view.toWorld({origin.x + size.x, origin.y + size.y}, origin);

    // Labelled ticks at 1, 2 or 5 times a power of ten, at least 100 px apart (more for wide
    // labels); unlabelled ticks between them where there's room.
    const float widest = font->CalcTextSizeA(fontSize, FLT_MAX, 0, "-00000").x;
    const float extent = std::max({std::fabs(w0.x), std::fabs(w1.x), std::fabs(w0.y), std::fabs(w1.y)});
    char sample[16];
    std::snprintf(sample, sizeof sample, "%d", -int(extent) - 1);
    const float spacing = std::max(std::min(widest, font->CalcTextSizeA(fontSize, FLT_MAX, 0, sample).x) + 40, 100.0f);
    int step = 1;
    for (int decade = 1; decade < 1000000; decade *= 10)
    {
        bool found = false;
        for (int m : {1, 2, 5})
            if (float(decade * m) * zoom >= spacing)
            {
                step = decade * m;
                found = true;
                break;
            }
        if (found)
            break;
    }
    // Between labels: fifths or halves of the step, the finer at least 12 px apart.
    int minor = step;
    for (int parts : {5, 2})
        if (step % parts == 0 && float(step / parts) * zoom >= 12)
        {
            minor = step / parts;
            break;
        }
    auto tickLength = [&](int v) {
        if (v % step == 0)
            return t;
        return step % 2 == 0 && v % (step / 2) == 0 ? t * 0.5f : t * 0.25f;
    };

    draw->AddRectFilled(iv(origin), {origin.x + size.x, origin.y + t}, ms::PANEL);
    draw->AddRectFilled(iv(origin), {origin.x + t, origin.y + size.y}, ms::PANEL);
    draw->AddLine({origin.x + t, origin.y + t}, {origin.x + size.x, origin.y + t}, ms::LINE);
    draw->AddLine({origin.x + t, origin.y + t}, {origin.x + t, origin.y + size.y}, ms::LINE);
    char label[16];
    for (int x = int(std::floor(w0.x / float(minor))) * minor; float(x) <= w1.x; x += minor)
    {
        const float sx = std::round(view.toScreen({float(x), 0}, origin).x);
        if (sx < origin.x + t)
            continue;
        const bool major = x % step == 0;
        draw->AddLine({sx, origin.y + t - tickLength(x)}, {sx, origin.y + t}, major ? ms::MUTED : ms::FAINT);
        if (major)
        {
            std::snprintf(label, sizeof label, "%d", x);
            draw->AddText(font, fontSize, {sx + 3, origin.y + 1}, ms::MUTED, label);
        }
    }
    for (int y = int(std::floor(w0.y / float(minor))) * minor; float(y) <= w1.y; y += minor)
    {
        const float sy = std::round(view.toScreen({0, float(y)}, origin).y);
        if (sy < origin.y + t)
            continue;
        const bool major = y % step == 0;
        draw->AddLine({origin.x + t - tickLength(y), sy}, {origin.x + t, sy}, major ? ms::MUTED : ms::FAINT);
        if (major)
        {
            // Turned a quarter, reading upwards, just below its tick (as the top ruler's are
            // right of theirs): drawn level at the pivot, then its vertices rotated about it.
            std::snprintf(label, sizeof label, "%d", y);
            const float width = font->CalcTextSizeA(fontSize, FLT_MAX, 0, label).x;
            const ImVec2 pivot{origin.x + 1, sy + 3 + width};
            const int first = draw->VtxBuffer.Size;
            draw->AddText(font, fontSize, pivot, ms::MUTED, label);
            for (int i = first; i < draw->VtxBuffer.Size; i++)
            {
                ImVec2 &p = draw->VtxBuffer[i].pos;
                p = {pivot.x + (p.y - pivot.y), pivot.y - (p.x - pivot.x)};
            }
        }
    }
    // The cursor's place.
    if (hasCursor_)
    {
        const CanvasPoint c = view.toScreen(cursor_, origin);
        if (c.x > origin.x + t)
            draw->AddLine({c.x, origin.y}, {c.x, origin.y + t}, ms::TOP);
        if (c.y > origin.y + t)
            draw->AddLine({origin.x, c.y}, {origin.x + t, c.y}, ms::TOP);
    }
    draw->AddRectFilled(iv(origin), {origin.x + t, origin.y + t}, ms::PANEL);
}

void CanvasPanel::finishBox(SceneDocument &doc, const PreviewScene &preview, CanvasPoint to)
{
    const CanvasPoint mn{std::min(boxFrom_.x, to.x), std::min(boxFrom_.y, to.y)};
    const CanvasPoint mx{std::max(boxFrom_.x, to.x), std::max(boxFrom_.y, to.y)};
    std::vector<Node *> touched;
    if (mx.x - mn.x < 2 && mx.y - mn.y < 2)
        return; // a click on empty space: nothing selected (done on the press)
    for (const CanvasItem &item : items_.items())
    {
        if (!item.pickable() || !item.node)
            continue;
        float x0 = item.corners[0].x, y0 = item.corners[0].y, x1 = x0, y1 = y0;
        for (const CanvasPoint &c : item.corners)
        {
            x0 = std::min(x0, c.x), y0 = std::min(y0, c.y);
            x1 = std::max(x1, c.x), y1 = std::max(y1, c.y);
        }
        if (x1 < mn.x || x0 > mx.x || y1 < mn.y || y0 > mx.y)
            continue; // doesn't touch the box
        touched.push_back(const_cast<Node *>(item.node));
    }
    selectBoxed(doc, preview, touched, boxAdds_);
}

void CanvasPanel::selectBoxed(SceneDocument &doc, const PreviewScene &preview, const std::vector<Node *> &nodes,
                              bool adds)
{
    std::vector<int> chosen = adds ? doc.selection() : std::vector<int>();
    for (const Node *node : nodes)
    {
        const int own = ownNodeAt(doc, preview, *node);
        if (own > 0 && !canvas_flags::locked(doc.file(), own) && std::find(chosen.begin(), chosen.end(), own) == chosen.end())
            chosen.push_back(own); // not the root: a box over the scene would take everything
    }
    doc.selectMany(chosen);
}

void CanvasPanel::commitGizmoDrag(SceneDocument &doc)
{
    std::string label, problem;
    OrderedJson values = gizmos_.finish(label, problem);
    if (!problem.empty())
        notify(problem);
    if (!values.empty() && dragOwner_ >= 0 && dragOwner_ < doc.nodeCount())
        doc.execute(std::make_unique<SetPropertiesCommand>(dragOwner_, dragInner_, std::move(values), label));
    dragOwner_ = -1;
}

void CanvasPanel::applyGizmoEdit(SceneDocument &doc, const GizmoEdit &edit)
{
    if (!edit.problem.empty())
        notify(edit.problem);
    if (!edit.values.empty() && doc.selected >= 0)
        doc.execute(std::make_unique<SetPropertiesCommand>(doc.selected, doc.selectedInner, edit.values, edit.label));
}

void CanvasPanel::notify(const std::string &text)
{
    notice_ = text;
    noticeUntil_ = ImGui::GetTime() + 4.0;
}

void CanvasPanel::frameSelection(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint size)
{
    CanvasPoint mn, mx;
    Node *n = doc.selected >= 0 ? preview.find(doc.selectedPath()) : preview.root();
    if (n && (items_.bounds(*n, mn, mx) || gizmos_.bounds(*n, mn, mx)))
        dv.view.frame(mn.x - 16, mn.y - 16, mx.x + 16, mx.y + 16, size.x, size.y);
}

void CanvasPanel::handleKeys(DocumentView &dv, SceneDocument &doc, PreviewScene &preview, CanvasPoint size)
{
    if (!panelHasFocus() || ImGui::GetIO().WantTextInput)
        return;
    if (dragging())
    {
        if (ImGui::Shortcut(ImGuiKey_Escape))
            cancelDrag(preview);
        return;
    }
    if (tabPressed())
    {
        // Between the scene's own view (3D for a 3D scene, else World) and Screens.
        const CanvasMode own = preview.hasThreeD() ? CanvasMode::ThreeD : CanvasMode::World;
        dv.mode = dv.mode == CanvasMode::Screens ? own : CanvasMode::Screens;
    }
    if (dv.mode == CanvasMode::ThreeD)
    {
        if (view3D_.flying())
            return; // W A S D Q E fly the camera
        Viewport3D::handleViewKeys(dv.orbit, preview);
        if (ImGui::Shortcut(ImGuiKey_F))
            Viewport3D::frame(dv.orbit, preview, doc.selected >= 0 ? preview.find(doc.selectedPath()) : nullptr);
        if (ImGui::Shortcut(ImGuiKey_T))
            localAxes_ = !localAxes_;
    }
    if (ImGui::Shortcut(ImGuiKey_Q))
        tool_.tool = CanvasTool::Select;
    if (ImGui::Shortcut(ImGuiKey_W))
        tool_.tool = CanvasTool::Move;
    if (ImGui::Shortcut(ImGuiKey_E))
        tool_.tool = CanvasTool::Rotate;
    if (ImGui::Shortcut(ImGuiKey_R))
        tool_.tool = CanvasTool::Scale;
    if (ImGui::Shortcut(ImGuiKey_F))
    {
        if (dv.mode == CanvasMode::World)
            frameSelection(dv, doc, preview, size);
        else if (dv.mode == CanvasMode::Screens)
        {
            dv.screensScale = 0; // fit again
            dv.screensPan = {0, 0};
        }
    }

    // Nudge: a pixel, or the grid with Shift (not a locked node).
    Node *n = doc.selected >= 0 && preview.root() && !canvas_flags::locked(doc.file(), doc.selected)
                  ? preview.find(doc.selectedPath())
                  : nullptr;
    if (const Node3D *n3 = n && dv.mode == CanvasMode::ThreeD && !dv.throughCamera ? n->as<Node3D>() : nullptr)
        nudge3D(doc, preview, dv.orbit, *n3);
    const Node2D *n2 = n ? n->as<Node2D>() : nullptr;
    if (!n2)
        return;
    const int step = ImGui::GetIO().KeyShift ? grid_ : 1;
    int dx = 0, dy = 0;
    const ImGuiInputFlags repeat = ImGuiInputFlags_Repeat;
    if (ImGui::Shortcut(ImGuiKey_LeftArrow, repeat) || ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_LeftArrow, repeat))
        dx = -step;
    if (ImGui::Shortcut(ImGuiKey_RightArrow, repeat) || ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_RightArrow, repeat))
        dx = step;
    if (ImGui::Shortcut(ImGuiKey_UpArrow, repeat) || ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_UpArrow, repeat))
        dy = -step;
    if (ImGui::Shortcut(ImGuiKey_DownArrow, repeat) || ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_DownArrow, repeat))
        dy = step;
    if (dx || dy)
    {
        const std::string label = doc.alsoSelected.empty() ? "Nudge " + std::string(n2->name()) : "Nudge";
        auto group = std::make_unique<CommandGroup>(label);
        group->add(std::make_unique<SetPropertiesCommand>(
            doc.selected, doc.selectedInner, OrderedJson{{"position", TransformTool::nudge(*n2, dx, dy)}}, label));
        for (int other : nodesAlongWithMain(doc))
            if (Node *o = preview.find(doc.nodePath(other)))
                if (const Node2D *o2 = o->as<Node2D>())
                    group->add(std::make_unique<SetPropertiesCommand>(
                        other, "", OrderedJson{{"position", TransformTool::nudge(*o2, dx, dy)}}, label));
        doc.execute(std::move(group));
    }
}

void CanvasPanel::nudge3D(SceneDocument &doc, PreviewScene &preview, const OrbitCamera &camera, const Node3D &main)
{
    auto pressed = [](ImGuiKey key) {
        return ImGui::Shortcut(key, ImGuiInputFlags_Repeat) || ImGui::Shortcut(ImGuiMod_Shift | key, ImGuiInputFlags_Repeat);
    };
    const int right = int(pressed(ImGuiKey_RightArrow)) - int(pressed(ImGuiKey_LeftArrow));
    const int forward = int(pressed(ImGuiKey_UpArrow)) - int(pressed(ImGuiKey_DownArrow));
    const int up = int(pressed(ImGuiKey_PageUp)) - int(pressed(ImGuiKey_PageDown));
    if (!right && !forward && !up)
        return;
    const float metres = ImGui::GetIO().KeyShift ? snap3D_.metres : 0.1f;
    const Vec3f step = (groundStep(camera, right, forward) + Vec3f{0, float(up), 0}) * metres;
    const std::string label = doc.alsoSelected.empty() ? "Nudge " + std::string(main.name()) : "Nudge";
    auto group = std::make_unique<CommandGroup>(label);
    group->add(std::make_unique<SetPropertiesCommand>(
        doc.selected, doc.selectedInner, OrderedJson{{"position", Viewport3D::movedPosition(main, step)}}, label));
    for (int other : nodesAlongWithMain(doc))
        if (const Node *o = preview.find(doc.nodePath(other)))
            if (const Node3D *o3 = o->as<Node3D>())
                group->add(std::make_unique<SetPropertiesCommand>(
                    other, "", OrderedJson{{"position", Viewport3D::movedPosition(*o3, step)}}, label));
    doc.execute(std::move(group));
}

void CanvasPanel::drawStatus(const DocumentView &dv, const std::vector<std::string> &problems, CanvasPoint origin,
                             CanvasPoint size)
{
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float h = ImGui::GetTextLineHeight() + 6;
    const ImVec2 a{origin.x, origin.y + size.y - h}, b{origin.x + size.x, origin.y + size.y};
    draw->AddRectFilled(a, b, withAlpha(monitor_style::PANEL, 220));
    char line[160];
    int n = 0;
    if (hasCursor_)
    {
        const int x = int(std::floor(cursor_.x)), y = int(std::floor(cursor_.y));
        n = std::snprintf(line, sizeof line, "x %d  y %d   tile %d, %d   ", x, y, x >> 3, y >> 3);
    }
    if (dv.mode == CanvasMode::World)
        std::snprintf(line + n, sizeof line - size_t(n), "zoom %d%%", int(std::lround(dv.view.zoom() * 100)));
    else if (dv.mode == CanvasMode::ThreeD)
        std::snprintf(line + n, sizeof line - size_t(n), "%s", view3D_.status(dv.orbit, dv.throughCamera).c_str());
    else
        std::snprintf(line + n, sizeof line - size_t(n), "as the DS shows it");
    draw->AddText({a.x + 8, a.y + 3}, monitor_style::MUTED, line);
    if (!notice_.empty() && ImGui::GetTime() < noticeUntil_)
    {
        const float w = ImGui::CalcTextSize(notice_.c_str()).x;
        draw->AddText({a.x + std::max(8.0f, (size.x - w) / 2), a.y + 3}, monitor_style::WARN, notice_.c_str());
    }

    if (!problems.empty())
    {
        char text[64];
        std::snprintf(text, sizeof text, "%d problem%s", int(problems.size()), problems.size() == 1 ? "" : "s");
        const float w = ImGui::CalcTextSize(text).x;
        const ImVec2 p{b.x - w - 10, a.y + 3};
        draw->AddText(p, monitor_style::WARN, text);
        const ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x >= p.x && m.x <= b.x && m.y >= a.y && m.y <= b.y)
        {
            ImGui::BeginTooltip();
            for (const std::string &pr : problems)
                ImGui::TextUnformatted(pr.c_str());
            ImGui::EndTooltip();
        }
    }
}

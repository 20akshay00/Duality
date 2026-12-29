// EditorApp's menu bar: the menus, and the Play widget at its right end. Split from editor_app.cpp.

#include "editor/app/editor_app.h"
#include "editor/app/editor_version.h"
#include "editor/widgets/editor_checkbox.h"

#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/sound/chip_sound_presets.h"
#include "duality/render/textures/texture.h"
#include "editor/app/editor_executable.h"
#include "editor/app/side_by_side.h"
#include "editor/app/window_frame.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/tree_edits/branch_scene.h"
#include "editor/document/tree_edits/delete_node_command.h"
#include "editor/document/tree_edits/duplicate_node_command.h"
#include "editor/document/tree_edits/make_scene_root_command.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "editor/document/tree_edits/node_clipboard.h"
#include "editor/document/tree_edits/reparent_to_new_node_command.h"
#include "editor/document/value_edits/set_canvas_flag_command.h"
#include "editor/document/value_edits/set_node_type_command.h"
#include "editor/document/value_edits/set_scene_settings_command.h"
#include "editor/project/game_folder/file_import.h"
#include "editor/project/game_folder/file_operations.h"
#include "editor/project/game_folder/recycle_bin.h"
#include "editor/project/node_types/scene_warnings.h"
#include "editor/project/node_types/script_template.h"
#include "editor/widgets/editor_icons.h"
#include "editor/widgets/editor_logo.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/toolbar_tooltip.h"

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"
#include "imgui_internal.h" // DockBuilder: the default layout

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

// --- Menu bar -----------------------------------------------------------------------------------

// Play, play this scene and stop, then the target, at the right end of the menu bar.
void EditorApp::drawPlayButtons()
{
    if (!project_.isOpen())
        return;
    const float s = iconSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const GameRunner::State state = runner_.state();
    const bool busy = state != GameRunner::State::Idle || pendingPlay_.has_value();
    const PlayTarget target = settings_.playTarget();
    // While Play builds (or sends to the DSi), the stage in place of the name: never silent.
    std::string stage = runner_.playStage();
    // Play waits for the types' build, which may be compiling the engine.
    if (const EngineCompileProgress engine = registry_.engineProgress(); pendingPlay_ && engine.total() > 0)
        stage = "Engine " + engine.text();
    const std::vector<EmulatorEntry> &emulators = settings_.emulators();
    const EmulatorEntry *emulator = findEmulator(emulators, settings_.playEmulator());
    const char *targetName = !stage.empty()                   ? stage.c_str()
                             : target == PlayTarget::DsiWifi  ? "DSi (Wi-Fi)"
                             : target == PlayTarget::Emulator ? (emulator ? emulator->name.c_str() : "No emulator")
                                                              : "PC host";
    const float arrow = std::round(ImGui::GetFontSize() * 0.45f); // a small chevron, not a square button
    // As wide as the longest stage, or the chosen emulator's name up to 12 em (a longer one is clipped).
    const float nameWidth = std::min(ImGui::CalcTextSize(targetName).x, ImGui::GetFontSize() * 12);
    const float comboWidth = std::max({ImGui::CalcTextSize("PC host").x, ImGui::CalcTextSize("DSi (Wi-Fi)").x,
                                       ImGui::CalcTextSize("DSi connecting").x,
                                       ImGui::CalcTextSize("Building 000 s").x,
                                       ImGui::CalcTextSize("Engine 000/000").x, nameWidth}) +
                             arrow + style.FramePadding.x * 3;
    const float width = 3 * (s + style.ItemSpacing.x) + comboWidth;
    // Inside the bar with a little room above and below, not down to the tabs under it.
    const ImRect bar = ImGui::GetCurrentWindow()->MenuBarRect();
    const float inset = std::round(3 * style.FontScaleDpi);
    const float h = std::max(s, std::round(bar.GetHeight() - 2 * inset));
    // Each placed at its own x on one line (in a menu bar, ImGui puts an item after the first back
    // on the bar's own line).
    const float y = std::round(bar.Min.y + (bar.GetHeight() - h) / 2);
    float x = std::round(bar.Max.x - width - style.WindowPadding.x);

    auto button = [&](const char *id, const char *icon, const char *command, ImU32 colour) {
        const AppCommand *c = commands_.find(command);
        const bool enabled = c && c->isEnabled();
        const ImVec2 at = {x, y};
        x += s + style.ItemSpacing.x;
        ImGui::SetCursorScreenPos(at);
        ImGui::InvisibleButton(id, {s, h});
        const bool hovered = enabled && ImGui::IsItemHovered();
        if (ImGui::IsItemClicked() && enabled)
            c->run();
        const ImU32 tint = !enabled ? monitor_style::FAINT : hovered ? monitor_style::BOTTOM : colour;
        drawIcon(ImGui::GetWindowDrawList(), {at.x, std::round(at.y + (h - s) / 2)}, editorIcons().ui(icon), tint);
        if (c && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s (%s)", c->label.c_str(), ImGui::GetKeyChordName(c->shortcut));
    };
    const bool running = state == GameRunner::State::Running;
    button("##play", "play", "play.run", running ? monitor_style::TOP : monitor_style::MUTED);
    button("##playScene", "play_scene", "play.scene", monitor_style::MUTED);
    button("##stop", "stop", "play.stop", busy ? monitor_style::ERR : monitor_style::MUTED);

    // The target: its name and a small chevron; a click opens the choices.
    {
        const ImVec2 at = {x, y};
        ImGui::SetCursorScreenPos(at);
        if (ImGui::InvisibleButton("##targetButton", {comboWidth, h}))
            ImGui::OpenPopup("##target");
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList *draw = ImGui::GetWindowDrawList();
        if (hovered || ImGui::IsPopupOpen("##target"))
            draw->AddRectFilled(at, {at.x + comboWidth, at.y + h}, ImGui::GetColorU32(ImGuiCol_HeaderHovered),
                                style.FrameRounding);
        draw->AddText({at.x + style.FramePadding.x, std::round(at.y + (h - ImGui::GetFontSize()) / 2)},
                      ImGui::GetColorU32(ImGuiCol_Text), targetName);
        // A chevron: two strokes, centred on the text's middle.
        const float cx = at.x + comboWidth - style.FramePadding.x - arrow / 2, cy = at.y + h / 2;
        const ImU32 ink = hovered ? monitor_style::BOTTOM : monitor_style::MUTED;
        const float t = std::max(1.0f, std::round(ImGui::GetStyle().FontScaleDpi * 1.5f));
        draw->AddLine({cx - arrow / 2, cy - arrow / 4}, {cx, cy + arrow / 4}, ink, t);
        draw->AddLine({cx, cy + arrow / 4}, {cx + arrow / 2, cy - arrow / 4}, ink, t);
        ImGui::SetNextWindowPos({at.x + comboWidth, at.y + h}, ImGuiCond_Always, {1, 0}); // right-aligned: on screen
    }
    toolbarTooltip("play.target", ImGuiHoveredFlags_DelayShort);
    if (ImGui::BeginPopup("##target"))
    {
        // Compact rows: the checkboxes take a frame's height, roomy for a menu; without the frames'
        // vertical padding the rows keep the menu's pitch.
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, editor_metrics::inGroup()});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, 0});
        if (ImGui::Selectable("PC host", target == PlayTarget::PcHost))
            commands_.run("play.onPc");
        // The user's emulators, by name: a list they edit, so not fixed commands.
        for (size_t i = 0; i < emulators.size(); i++)
        {
            ImGui::PushID(int(i));
            if (ImGui::Selectable(emulators[i].name.c_str(), target == PlayTarget::Emulator && emulator == &emulators[i]))
            {
                settings_.setPlayTarget(PlayTarget::Emulator);
                settings_.setPlayEmulator(emulators[i].name);
                settings_.save();
            }
            ImGui::PopID();
        }
        if (ImGui::Selectable("DSi (Wi-Fi)", target == PlayTarget::DsiWifi))
            commands_.run("play.onDsi");
        ImGui::Separator();
        if (ImGui::Selectable("Emulators..."))
            commands_.run("edit.editorSettings");
        // The PC host's debug options: kept open while they're ticked.
        ImGui::Separator();
        ImGui::TextDisabled("On the PC host");
        PlayOptions o = settings_.playOptions();
        bool changed = editor_checkbox::draw("Collision shapes (F2)", &o.shapes);
        changed |= editor_checkbox::draw("Start paused (F6 resume, F7 step)", &o.paused);
        changed |= editor_checkbox::draw("Resource monitor (F4)", &o.monitor);
        changed |= editor_checkbox::draw("Muted", &o.muted);
        changed |= editor_checkbox::draw("Restart on save", &o.restartOnSave);
        ImGui::SetItemTooltip("Saving a script in source/ rebuilds the running game, then restarts it in the scene "
                              "it was in, from that scene's beginning. If the build fails, the game keeps running.\n"
                              "Two players begin again where Play began, since their connection ends.");
        changed |= editor_checkbox::draw("Two players (two windows)", &o.twoPlayers);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("Runs the game twice, side by side, as two consoles that can find each other\n(a LocalSession). The keyboard goes to the window you click; the second is muted.");
        const char *scales[] = {"Window: default (3x)", "Window: 1x", "Window: 2x", "Window: 3x", "Window: 4x"};
        ImGui::SetNextItemWidth(ImGui::CalcTextSize(scales[0]).x + ImGui::GetFrameHeight() * 2);
        changed |= ImGui::Combo("##scale", &o.scale, scales, 5);
        if (changed)
        {
            settings_.setPlayOptions(o);
            settings_.save();
        }
        ImGui::PopStyleVar(2);
        ImGui::EndPopup();
    }
    if (state == GameRunner::State::Building || pendingPlay_)
    {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED), "building...");
    }
}


void EditorApp::drawMenus()
{
    const editor_metrics::MenuSpacing spacing;
    if (!ImGui::BeginMainMenuBar())
        return;
    if (ImGui::BeginMenu("File"))
    {
        commands_.menuItem("scene.new");
        commands_.menuItem("file.quickOpen");
        commands_.menuItem("file.projectList");
        commands_.menuItem("file.openProject");
        ImGui::Separator();
        commands_.menuItem("file.save");
        commands_.menuItem("file.saveAll");
        commands_.menuItem("file.closeScene");
        ImGui::Separator();
        commands_.menuItem("file.quit");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit"))
    {
        // Undo / redo name the change they act on.
        SceneDocument *doc = scenes_.active();
        const SceneCommand *undo = doc ? doc->history().nextUndo() : nullptr;
        const SceneCommand *redo = doc ? doc->history().nextRedo() : nullptr;
        const std::string undoLabel = undo ? "Undo " + undo->label() : "Undo";
        const std::string redoLabel = redo ? "Redo " + redo->label() : "Redo";
        if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, undo != nullptr))
            commands_.run("edit.undo");
        if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Shift+Z", false, redo != nullptr))
            commands_.run("edit.redo");
        ImGui::Separator();
        commands_.menuItem("edit.editorSettings");
        ImGui::Separator();
        commands_.menuItem("edit.reinstallToolchain");
        commands_.menuItem("edit.removeToolchain");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Scene"))
    {
        commands_.menuItem("node.add");
        commands_.menuItem("node.instance");
        ImGui::Separator();
        commands_.menuItem("node.copy");
        commands_.menuItem("node.cut");
        commands_.menuItem("node.paste");
        commands_.menuItem("node.duplicate");
        commands_.menuItem("node.delete");
        ImGui::Separator();
        commands_.menuItem("node.saveBranch");
        commands_.menuItem("node.makeLocal");
        ImGui::Separator();
        commands_.menuItem("node.changeType");
        commands_.menuItem("node.attachScript");
        commands_.menuItem("node.detachScript");
        commands_.menuItem("node.openScript");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View"))
    {
        commands_.menuItem("view.commandPalette");
        commands_.menuItem("view.resetLayout");
        commands_.menuItem("view.sideBySide");
        commands_.menuItem("view.strings");
        if (ImGui::BeginMenu("UI scale"))
        {
            for (int percent : {80, 90, 100, 110, 120, 125, 135, 150, 175, 200})
            {
                const float f = percent / 100.0f;
                const std::string label = std::to_string(percent) + " %";
                if (ImGui::MenuItem(label.c_str(), nullptr, std::abs(settings_.uiScale() - f) < 0.01f))
                    pendingUiScale_ = f;
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Project"))
    {
        commands_.menuItem("project.settings");
        commands_.menuItem("project.export");
        ImGui::Separator();
        // A DSi running dlreceive or a debug build: its log lines in Output (docs/learning/remote-run.html).
        if (ImGui::MenuItem("Watch the DSi (Wi-Fi)", nullptr, dsiWatch_.watching()))
            dsiWatch_.toggle(log_);
        ImGui::Separator();
        commands_.menuItem("project.rescan");
        ImGui::EndMenu();
    }
    // Views a game copies in and restyles: each templates/ folder is a submenu (view_templates.h).
    if (ImGui::BeginMenu("Templates", !viewTemplates_.empty()))
    {
        for (size_t f = 0; f < viewTemplates_.size(); f++)
        {
            const ViewTemplateFolder &folder = viewTemplates_[f];
            if (!ImGui::BeginMenu(folder.menu.c_str()))
                continue;
            for (size_t v = 0; v < folder.views.size(); v++)
            {
                commands_.menuItem("templates.add." + std::to_string(f) + "." + std::to_string(v), folder.views[v].name);
                if (ImGui::IsItemHovered() && !folder.views[v].description.empty())
                    ImGui::SetTooltip("%s", folder.views[v].description.c_str());
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help"))
    {
        commands_.menuItem("help.docs");
        commands_.menuItem("help.logs");
        ImGui::Separator();
        // Which build this is, for a bug report (the log file's first line says it too).
        ImGui::TextDisabled("duality %s", EDITOR_VERSION);
        ImGui::EndMenu();
    }
    drawPlayButtons();
    ImGui::EndMainMenuBar();
}

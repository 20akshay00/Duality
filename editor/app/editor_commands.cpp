// EditorApp's commands: every action with an id, a label, a shortcut and when it's enabled
// (app_command_list.h); menus, the palette and the panels run them by id. Split from editor_app.cpp.

#include "editor/app/editor_app.h"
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

// --- Commands ------------------------------------------------------------------------------------

void EditorApp::registerCommands()
{
    auto hasScene = [this] { return scenes_.active() != nullptr; };
    commands_.add({"file.openProject", "Open project...", ImGuiMod_Ctrl | ImGuiKey_O, false,
                   [this] { chooseProjectFolder(); }, {}});
    commands_.add({"file.projectList", "Project list...", ImGuiKey_None, false, [this] { requestProjectList(); },
                   [this] { return project_.isOpen(); }});
    commands_.add({"file.quickOpen", "Quick open...", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_O, false,
                   [this] { openQuickOpen(); }, [this] { return project_.isOpen(); }});
    commands_.add({"file.save", "Save scene", ImGuiMod_Ctrl | ImGuiKey_S, true,
                   [this] {
                       saveScene(*scenes_.active());
                       animationPanel_.saveAll(log_);
                   },
                   hasScene});
    commands_.add({"file.saveAll", "Save all scenes", ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_S, true,
                   [this] {
                       SceneDocument *untitled = nullptr; // the first untitled one asks its name
                       for (int i = 0; i < scenes_.count(); i++)
                           if (!scenes_.at(i).untitled())
                               saveScene(scenes_.at(i));
                           else if (!untitled && scenes_.at(i).isDirty())
                               untitled = &scenes_.at(i);
                       if (untitled)
                           saveScene(*untitled);
                       animationPanel_.saveAll(log_);
                   },
                   [this] { return scenes_.anyDirty() || animationPanel_.anyDirty(); }});
    commands_.add({"file.closeScene", "Close scene", ImGuiMod_Ctrl | ImGuiKey_W, false,
                   [this] { requestClose(*scenes_.active()); }, hasScene});
    commands_.add({"file.quit", "Quit", ImGuiMod_Ctrl | ImGuiKey_Q, true, [this] { requestQuit(); }, {}});
    // While the Animation panel has the focus, Undo and Redo go to its file.
    commands_.add({"edit.undo", "Undo", ImGuiMod_Ctrl | ImGuiKey_Z, false,
                   [this] {
                       if (animationPanel_.hasFocus())
                           animationPanel_.undo();
                       else
                           scenes_.active()->undo();
                   },
                   [this] {
                       return animationPanel_.hasFocus() ? animationPanel_.canUndo()
                                                         : scenes_.active() && scenes_.active()->history().canUndo();
                   }});
    commands_.add({"edit.redo", "Redo", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, false,
                   [this] {
                       if (animationPanel_.hasFocus())
                           animationPanel_.redo();
                       else
                           scenes_.active()->redo();
                   },
                   [this] {
                       return animationPanel_.hasFocus() ? animationPanel_.canRedo()
                                                         : scenes_.active() && scenes_.active()->history().canRedo();
                   }});
    // Scenes and nodes (docs/editor-plan.md, sections 5.2 and 5.3).
    auto canAdd = [this] { return scenes_.active() && scenes_.active()->nodeCount() > 0; };
    auto ownSelection = [this] {
        const SceneDocument *doc = editableSelection();
        return doc && doc->selected > 0; // not the root
    };
    commands_.add({"scene.new", "New scene", ImGuiMod_Ctrl | ImGuiKey_N, false, [this] { newScene(); },
                   [this] { return project_.isOpen(); }});
    // The Scene panel's "Other node..." for an empty scene's root (in no menu).
    commands_.add({"scene.chooseRoot", "Choose the scene's root...", ImGuiKey_None, false,
                   [this] { addDialog_.open(AddNodeDialog::Purpose::Root); },
                   [this] { return scenes_.active() && scenes_.active()->nodeCount() == 0; }});
    commands_.add({"node.add", "Add child node...", ImGuiMod_Ctrl | ImGuiKey_A, false,
                   [this] { addDialog_.open(AddNodeDialog::Purpose::AddChild); }, canAdd});
    commands_.add({"node.instance", "Instance a scene...", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_A, false,
                   [this] { instanceDialog_.open(); }, canAdd});
    commands_.add({"node.duplicate", "Duplicate node", ImGuiMod_Ctrl | ImGuiKey_D, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<DuplicateNodeCommand>(doc->selection()));
                   },
                   ownSelection});
    commands_.add({"node.delete", "Delete node", ImGuiKey_Delete, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<DeleteNodeCommand>(doc->selection()));
                   },
                   ownSelection});
    // Copy, cut and paste: the branch goes to the system clipboard as JSON (node_clipboard.h).
    auto anySelection = [this] {
        const SceneDocument *doc = editableSelection();
        return doc && doc->selected >= 0;
    };
    commands_.add({"node.copy", "Copy node", ImGuiMod_Ctrl | ImGuiKey_C, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       ImGui::SetClipboardText(copyNodeBranches(doc->file(), doc->selection()).c_str());
                   },
                   anySelection});
    commands_.add({"node.cut", "Cut node", ImGuiMod_Ctrl | ImGuiKey_X, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       ImGui::SetClipboardText(copyNodeBranches(doc->file(), doc->selection()).c_str());
                       doc->execute(std::make_unique<DeleteNodeCommand>(doc->selection()));
                   },
                   ownSelection});
    commands_.add({"node.paste", "Paste node", ImGuiMod_Ctrl | ImGuiKey_V, false,
                   [this] {
                       SceneDocument *doc = scenes_.active();
                       const char *clip = ImGui::GetClipboardText();
                       std::vector<NodeBranch> branches = clip ? readNodeBranches(clip) : std::vector<NodeBranch>();
                       if (branches.empty())
                       {
                           log_.info("Paste: the clipboard holds no nodes (copy one with Ctrl+C)");
                           return;
                       }
                       // Under the selected node of this scene (a node inside an instance: its instance).
                       const int parent = doc->selected >= 0 ? doc->selected : 0;
                       doc->execute(std::make_unique<PasteNodesCommand>(parent, std::move(branches)));
                   },
                   [this] { return scenes_.active() != nullptr && scenes_.active()->nodeCount() > 0; }});
    // Lock and group (editor/document/scene_queries/canvas_flags.h): the selected nodes of this scene; each
    // command is enabled while some selected node would change.
    auto setFlag = [this](CanvasFlag flag, bool on) {
        return [this, flag, on] {
            SceneDocument *doc = editableSelection();
            std::vector<int> nodes;
            for (int n : doc->selection())
                if (canvas_flags::has(doc->file(), n, flag) != on)
                    nodes.push_back(n);
            doc->execute(std::make_unique<SetCanvasFlagCommand>(std::move(nodes), flag, on));
        };
    };
    auto canSetFlag = [this](CanvasFlag flag, bool on) {
        return [this, flag, on] {
            const SceneDocument *doc = editableSelection();
            if (!doc || doc->selected < 0)
                return false;
            for (int n : doc->selection())
                if (canvas_flags::has(doc->file(), n, flag) != on)
                    return true;
            return false;
        };
    };
    commands_.add({"node.lock", "Lock", ImGuiMod_Ctrl | ImGuiKey_L, false,
                   setFlag(CanvasFlag::Locked, true), canSetFlag(CanvasFlag::Locked, true)});
    commands_.add({"node.unlock", "Unlock", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_L, false,
                   setFlag(CanvasFlag::Locked, false), canSetFlag(CanvasFlag::Locked, false)});
    commands_.add({"node.group", "Group", ImGuiMod_Ctrl | ImGuiKey_G, false,
                   setFlag(CanvasFlag::Grouped, true), canSetFlag(CanvasFlag::Grouped, true)});
    commands_.add({"node.ungroup", "Ungroup", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_G, false,
                   setFlag(CanvasFlag::Grouped, false), canSetFlag(CanvasFlag::Grouped, false)});
    // Among its siblings: later ones are drawn in front (and processed later).
    auto siblingPlace = [this](int step) {
        const SceneDocument *doc = editableSelection();
        if (!doc || doc->selected <= 0 || !doc->alsoSelected.empty())
            return -1;
        const std::vector<int> siblings = doc->siblingsOf(doc->selected);
        const auto at = std::find(siblings.begin(), siblings.end(), doc->selected);
        const int place = at == siblings.end() ? -1 : int(at - siblings.begin()) + step;
        return place >= 0 && place < int(siblings.size()) ? place : -1;
    };
    commands_.add({"node.moveUp", "Move up", ImGuiMod_Ctrl | ImGuiKey_UpArrow, false,
                   [this, siblingPlace] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<MoveNodeCommand>(doc->selected, doc->parentOf(doc->selected),
                                                                      siblingPlace(-1),
                                                                      doc->innerParentOf(doc->selected)));
                   },
                   [siblingPlace] { return siblingPlace(-1) >= 0; }});
    commands_.add({"node.moveDown", "Move down", ImGuiMod_Ctrl | ImGuiKey_DownArrow, false,
                   [this, siblingPlace] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<MoveNodeCommand>(doc->selected, doc->parentOf(doc->selected),
                                                                      siblingPlace(1),
                                                                      doc->innerParentOf(doc->selected)));
                   },
                   [siblingPlace] { return siblingPlace(1) >= 0; }});
    // Its path as scene files and NodeRef properties name it ("Ship/Hull"; "." for the root).
    commands_.add({"node.copyPath", "Copy node path", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_C, false,
                   [this] {
                       const SceneDocument *doc = editableSelection();
                       const std::string path = doc->nodePath(doc->selected);
                       ImGui::SetClipboardText(path.empty() ? "." : path.c_str());
                       log_.info("Copied the path " + (path.empty() ? std::string(".") : path));
                   },
                   anySelection});
    commands_.add({"node.reparentNew", "Reparent to new node...", ImGuiKey_None, false,
                   [this] { addDialog_.open(AddNodeDialog::Purpose::ReparentToNew); }, ownSelection});
    commands_.add({"node.makeRoot", "Make scene root", ImGuiKey_None, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<MakeSceneRootCommand>(doc->selected));
                   },
                   [this] {
                       const SceneDocument *doc = editableSelection();
                       return doc && doc->selected > 0 && doc->alsoSelected.empty();
                   }});
    commands_.add({"node.saveBranch", "Save branch as scene...", ImGuiKey_None, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       saveBranchName_ = doc->nodeName(doc->selected);
                       if (!saveBranchName_.empty())
                           saveBranchName_[0] = char(std::tolower(static_cast<unsigned char>(saveBranchName_[0])));
                       saveBranchOpening_ = true;
                   },
                   ownSelection});
    commands_.add({"node.makeLocal", "Make local", ImGuiKey_None, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       const std::string scene = doc->node(doc->selected).value("instance", std::string());
                       const std::optional<std::string> text = sceneText(scene);
                       if (!text)
                       {
                           log_.warning("Make local: there is no scene '" + scene + "' to read");
                           return;
                       }
                       doc->execute(std::make_unique<MakeLocalCommand>(doc->selected, *text));
                   },
                   [this] {
                       const SceneDocument *doc = editableSelection();
                       return doc && doc->selected >= 0 && doc->node(doc->selected).contains("instance");
                   }});
    commands_.add({"node.changeType", "Change type...", ImGuiKey_None, false,
                   [this] { addDialog_.open(AddNodeDialog::Purpose::ChangeType); },
                   [this] {
                       // A node of this file with a type of its own; an instance's type is its
                       // scene's (Attach script gives it a derived one).
                       const SceneDocument *doc = editableSelection();
                       return doc && doc->node(doc->selected).contains("type") && !doc->node(doc->selected).contains("instance");
                   }});
    commands_.add({"node.attachScript", "Attach script...", ImGuiKey_None, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       const SceneTextSource sources = [this](const std::string &name) { return sceneText(name); };
                       const std::string type = resolveNodeValues(doc->file(), doc->selected, "", sources).type;
                       attachDialog_.open({scriptClassName(doc->nodeName(doc->selected)), type, "source"});
                   },
                   [this] {
                       // A node of this file: a type of its own, or an instance (a script on it
                       // derives from its scene root's type).
                       const SceneDocument *doc = editableSelection();
                       return project_.isOpen() && doc &&
                              (doc->node(doc->selected).contains("type") || doc->node(doc->selected).contains("instance"));
                   }});
    commands_.add({"node.detachScript", "Detach script", ImGuiKey_None, false,
                   [this] {
                       SceneDocument *doc = editableSelection();
                       const OrderedJson &node = doc->node(doc->selected);
                       const CatalogType *script = assets_.catalog().find(node.value("type", std::string()));
                       // An instance goes back to its scene root's type; another node to its script's base.
                       const std::string type = node.contains("instance") ? "" : (script->base.empty() ? "Node" : script->base);
                       doc->execute(std::make_unique<SetNodeTypeCommand>(doc->selected, type));
                   },
                   [this] {
                       const SceneDocument *doc = editableSelection();
                       if (!doc || !doc->node(doc->selected).contains("type"))
                           return false;
                       const CatalogType *t = assets_.catalog().find(doc->node(doc->selected).value("type", std::string()));
                       return t && t->game;
                   }});
    commands_.add({"node.openScript", "Open script", ImGuiKey_None, false,
                   [this] { openScript(*selectedScript()); }, [this] { return selectedScript() != nullptr; }});
    commands_.add({"edit.editorSettings", "Editor settings...", ImGuiKey_None, false,
                   [this] { editorSettings_.open(settings_); }, {}});
    // duality's own toolchain (docs/toolchain-plan.md, D3). Reinstall needs a Linux or macOS full
    // zip's package files; Windows' full zip carries its toolchain installed.
    commands_.add({"edit.reinstallToolchain", "Reinstall toolchain", ImGuiKey_None, false,
                   [this] {
                       log_.info("Installing duality's toolchain again from toolchain/packages");
                       toolchainInstall_.install(engineFolder_);
                   },
                   [this] { return toolchain_.bundledInstallable && !toolchainInstall_.running(); }});
    commands_.add({"edit.removeToolchain", "Remove toolchain...", ImGuiKey_None, false,
                   [this] { removeToolchainAsked_ = true; },
                   [this] {
                       std::error_code error;
                       return !toolchainInstall_.running() &&
                              std::filesystem::exists(utf8Path(engineFolder_) / "toolchain", error);
                   }});
    commands_.add({"view.commandPalette", "Command palette", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, true,
                   [this] { palette_.open(); }, {}});
    commands_.add({"view.resetLayout", "Reset panel layout", ImGuiKey_None, false, [this] { resetLayout_ = true; }, {}});
    commands_.add({"view.strings", "Strings", ImGuiKey_None, false, [this] { openStrings(); },
                   [this] { return project_.isOpen(); }});
    commands_.add({"view.sideBySide", "Editor and code side by side", ImGuiKey_None, false,
                   [this] {
                       bool ok = false;
                       const std::string folder = utf8Text(utf8Path(project_.folder()).filename());
                       const std::string message = placeSideBySide(window_, folder, ok);
                       if (ok)
                           log_.info(message);
                       else
                           log_.warning(message);
                   },
                   {}});
    commands_.add({"play.run", "Play", ImGuiKey_F5, true, [this] { play(false); }, [this] { return project_.isOpen(); }});
    commands_.add({"play.scene", "Play this scene", ImGuiKey_F6, true, [this] { play(true); }, hasScene});
    commands_.add({"play.stop", "Stop the game", ImGuiKey_F8, true,
                   [this] {
                       pendingPlay_.reset();
                       // On the DSi: the game is asked to quit (back to dlreceive, D9).
                       if (runner_.target() == PlayTarget::DsiWifi && runner_.state() == GameRunner::State::Running)
                           runner_.quitOnDsi();
                       else
                           runner_.stop();
                   },
                   [this] { return runner_.state() != GameRunner::State::Idle || pendingPlay_.has_value(); }});
    commands_.add({"play.onPc", "Play on the PC host", ImGuiKey_None, false,
                   [this] {
                       settings_.setPlayTarget(PlayTarget::PcHost);
                       settings_.save();
                   },
                   {}});
    commands_.add({"play.onDsi", "Play on the DSi (Wi-Fi)", ImGuiKey_None, false,
                   [this] {
                       settings_.setPlayTarget(PlayTarget::DsiWifi);
                       settings_.save();
                   },
                   {}});
    commands_.add({"project.export", "Export ROM...", ImGuiKey_None, false, [this] { chooseExportFolder(); },
                   [this] { return project_.isOpen() && runner_.state() == GameRunner::State::Idle; }});
    commands_.add({"help.docs", "Docs", ImGuiKey_F1, true, [this] { showDocs(); }, {}});
    commands_.add({"help.logs", "Open logs folder", ImGuiKey_None, false,
                   [this] { openExternally(utf8Text(log_.filePath().parent_path())); },
                   [this] { return !log_.filePath().empty(); }});
    commands_.add({"project.settings", "Project settings...", ImGuiKey_None, false,
                   [this] { projectSettings_.open(project_.folder()); }, [this] { return project_.isOpen(); }});
    commands_.add({"project.rescan", "Rescan the project's scenes", ImGuiKey_None, false,
                   [this] {
                       project_.rescan();
                       loadAssets();
                   },
                   [this] { return project_.isOpen(); }});
}

// The Templates menu: one command per view in each of duality's templates/ folders (dialogue: D4 in
// docs/dialogue-plan.md; items: F10c in docs/game-features-plan.md).
void EditorApp::registerViewTemplateCommands()
{
    std::vector<std::string> errors;
    viewTemplates_ = readViewTemplateFolders(engineFolder_ + "/templates", errors);
    for (const std::string &error : errors)
        log_.warning("Templates: " + error);
    for (size_t f = 0; f < viewTemplates_.size(); f++)
        for (size_t v = 0; v < viewTemplates_[f].views.size(); v++)
            commands_.add({"templates.add." + std::to_string(f) + "." + std::to_string(v),
                           "Add template: " + viewTemplates_[f].menu + " > " + viewTemplates_[f].views[v].name,
                           ImGuiKey_None, false,
                           [this, f, v] { addViewTemplate(viewTemplates_[f], viewTemplates_[f].views[v]); },
                           [this] { return project_.isOpen(); }});
}

void EditorApp::addViewTemplate(const ViewTemplateFolder &folder, const ViewTemplate &view)
{
    const ViewTemplateCopy copy = copyViewTemplate(view, folder.folder, project_.folder());
    for (const std::string &file : copy.copied)
        log_.info(view.name + ": copied " + file);
    for (const std::string &file : copy.kept)
        log_.warning(view.name + ": " + file + " is already in the game; kept it, not copied over");
    for (const std::string &problem : copy.errors)
        log_.error(view.name + ": " + problem);
    project_.rescan();
    loadAssets();
    // scenes/NAME.scene.json -> NAME
    const std::string prefix = "scenes/", suffix = ".scene.json";
    if (view.scene.rfind(prefix, 0) == 0 && view.scene.size() > prefix.size() + suffix.size())
        openScene(view.scene.substr(prefix.size(), view.scene.size() - prefix.size() - suffix.size()));
    log_.info(view.name + ": instance its scene in yours; its script's first comment says how to connect it.");
}

// --- Projects and scenes -----------------------------------------------------------------------

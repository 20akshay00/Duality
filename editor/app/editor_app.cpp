#include "editor/app/editor_checkbox.h"
#include "editor/app/editor_app.h"

#include "editor/app/editor_icons.h"
#include "editor/app/editor_logo.h"
#include "editor/app/window_frame.h"
#include "editor/app/editor_tooltip.h"
#include "editor/app/menu_spacing.h"
#include "editor/document/make_scene_root_command.h"
#include "editor/document/move_node_command.h"
#include "editor/document/reparent_to_new_node_command.h"
#include "editor/document/set_canvas_flag_command.h"
#include "editor/document/set_scene_settings_command.h"
#include "editor/document/utf8_path.h"
#include "editor/document/add_node_command.h"
#include "editor/document/delete_node_command.h"
#include "editor/document/duplicate_node_command.h"
#include "editor/document/node_clipboard.h"
#include "editor/document/branch_scene.h"
#include "editor/document/node_values.h"
#include "editor/document/set_node_type_command.h"
#include "editor/app/text_input.h"
#include "editor/project/file_import.h"
#include "editor/project/file_operations.h"
#include "editor/app/recycle_bin.h"
#include "editor/app/side_by_side.h"
#include "editor/app/editor_executable.h"
#include "editor/project/scene_warnings.h"
#include "editor/document/node_values.h"
#include "editor/project/script_template.h"
#include "editor/panels/panel_focus.h"
#include "duality/render/texture.h"
#include "duality/tools/chip_sound_presets.h"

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

namespace {

constexpr int WIDTH = 1440, HEIGHT = 900; // logical pixels, before the display's scale

} // namespace

// --- Life cycle ----------------------------------------------------------------------------------

int EditorApp::run(const std::string &projectFolder)
{
    if (!init())
        return 1;
    registerCommands();
    if (!projectFolder.empty())
        openProject(projectFolder);
    else if (!settings_.recentProjects().empty())
        openProject(settings_.recentProjects().front());

    while (running_)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
            dropEvent(event);
            if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                                 event.window.windowID == SDL_GetWindowID(window_)))
                requestQuit();
        }
        if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED)
        {
            SDL_Delay(50);
            continue;
        }
        pollDialogs();
        if (pendingUiScale_ > 0)
        {
            settings_.setUiScale(pendingUiScale_);
            settings_.save();
            pendingUiScale_ = 0;
            applyScale();
        }
        frame();
    }
    shutdown();
    return 0;
}

bool EditorApp::init()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        log_.error(std::string("SDL_Init failed: ") + SDL_GetError());
        return false;
    }
    settings_.load();
    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    displayScale_ = scale > 0 ? scale : 1.0f;
    // Maximized on the display; its restored size fits inside it.
    SDL_Rect usable{0, 0, int(WIDTH * displayScale_), int(HEIGHT * displayScale_)};
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
    const int w = std::min(int(WIDTH * displayScale_), usable.w), h = std::min(int(HEIGHT * displayScale_), usable.h);
    if (!SDL_CreateWindowAndRenderer("duality editor", w, h,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_MAXIMIZED |
                                         SDL_WINDOW_HIDDEN,
                                     &window_, &renderer_))
    {
        log_.error(std::string("can't open a window: ") + SDL_GetError());
        return false;
    }
    window_frame::useDarkTitleBar(window_); // before it's shown
    SDL_ShowWindow(window_);
    SDL_SetRenderVSync(renderer_, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    layoutPath_ = settings_.layoutPath();
    resetLayout_ = layoutPath_.empty() || !std::filesystem::exists(utf8Path(layoutPath_));
    io.IniFilename = layoutPath_.empty() ? nullptr : layoutPath_.c_str();
    applyScale();
    ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer3_Init(renderer_);

    // The engine for the canvas's preview. The editor lives in the duality folder's
    // build/editor/, so the engine's own files (fonts/) are two levels up.
    std::filesystem::path engine = (utf8Path(SDL_GetBasePath()) / ".." / "..").lexically_normal();
    engineFolder_ = utf8Text(engine);
    std::replace(engineFolder_.begin(), engineFolder_.end(), '\\', '/');
    while (engineFolder_.size() > 1 && engineFolder_.back() == '/')
        engineFolder_.pop_back();
    preview_ = std::make_unique<PreviewScene>();
    alongside_ = std::make_unique<PreviewScene>();
    canvasTextures_ = std::make_unique<CanvasTextures>(renderer_);

    std::vector<std::string> messages;
    editorIcons().load(engineFolder_ + "/editor/icons", messages);
    for (const std::string &m : messages)
        log_.warning(m);
    setWindowIcon();
    return true;
}

void EditorApp::applyScale()
{
    const float scale = displayScale_ * settings_.uiScale();
    fonts_ = monitor_style::apply(scale);
    // The editor's own: popups, dialogs and floating windows have a light edge (PopupBorderSize;
    // a floating window pushes WindowBorderSize), so they stand off the panels behind them; and a
    // panel stops shrinking at a usable width (docking's splitters keep to WindowMinSize).
    ImGuiStyle &style = ImGui::GetStyle();
    style.Colors[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(monitor_style::rgb(0x4a4655));
    style.PopupBorderSize = std::max(1.0f, std::round(scale));
    style.WindowMinSize = {std::round(200 * scale), std::round(64 * scale)};
    // The layout's sizes are pixels: made at another scale, start from the default one. Also
    // when the default layout changed (a panel added or renamed: LAYOUT_VERSION).
    if (std::abs(settings_.layoutScale() - scale) > 0.01f || settings_.layoutVersion() != LAYOUT_VERSION)
    {
        // As on a first run: no saved layout (before the first frame, ImGui hasn't read the
        // file yet; later, its settings in memory go).
        if (ImGui::GetCurrentContext()->SettingsLoaded)
            ImGui::ClearIniSettings();
        else if (!layoutPath_.empty())
        {
            std::error_code ec;
            std::filesystem::remove(utf8Path(layoutPath_), ec);
        }
        resetLayout_ = true;
        settings_.setLayoutScale(scale);
        settings_.setLayoutVersion(LAYOUT_VERSION);
        settings_.save();
    }
}

// The logo at 256 pixels as the window's icon (the system scales it down).
void EditorApp::setWindowIcon()
{
    constexpr int SIZE = 256;
    std::vector<uint8_t> pixels = editor_logo::render(SIZE);
    SDL_Surface *surface = SDL_CreateSurfaceFrom(SIZE, SIZE, SDL_PIXELFORMAT_RGBA32, pixels.data(), SIZE * 4);
    if (!surface)
        return;
    SDL_SetWindowIcon(window_, surface);
    SDL_DestroySurface(surface);
}

void EditorApp::shutdown()
{
    settings_.save();
    // The preview's nodes use the assets' textures and maps: they go first.
    preview_.reset();
    assets_.clear();
    canvasTextures_.reset();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

// --- Commands ------------------------------------------------------------------------------------

void EditorApp::registerCommands()
{
    auto hasScene = [this] { return scenes_.active() != nullptr; };
    commands_.add({"file.openProject", "Open project...", ImGuiMod_Ctrl | ImGuiKey_O, false,
                   [this] { chooseProjectFolder(); }, {}});
    commands_.add({"file.quickOpen", "Quick open...", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_O, false,
                   [this] { openQuickOpen(); }, [this] { return project_.isOpen(); }});
    commands_.add({"file.save", "Save scene", ImGuiMod_Ctrl | ImGuiKey_S, true,
                   [this] { saveScene(*scenes_.active()); }, hasScene});
    commands_.add({"file.saveAll", "Save all scenes", ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_S, true,
                   [this] {
                       for (int i = 0; i < scenes_.count(); i++)
                           saveScene(scenes_.at(i));
                   },
                   [this] { return scenes_.anyDirty(); }});
    commands_.add({"file.closeScene", "Close scene", ImGuiMod_Ctrl | ImGuiKey_W, false,
                   [this] { requestClose(*scenes_.active()); }, hasScene});
    commands_.add({"file.quit", "Quit", ImGuiMod_Ctrl | ImGuiKey_Q, true, [this] { requestQuit(); }, {}});
    commands_.add({"edit.undo", "Undo", ImGuiMod_Ctrl | ImGuiKey_Z, false, [this] { scenes_.active()->undo(); },
                   [this] { return scenes_.active() && scenes_.active()->history().canUndo(); }});
    commands_.add({"edit.redo", "Redo", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, false,
                   [this] { scenes_.active()->redo(); },
                   [this] { return scenes_.active() && scenes_.active()->history().canRedo(); }});
    // Scenes and nodes (docs/editor-plan.md, sections 5.2 and 5.3).
    auto canAdd = [this] { return scenes_.active() && scenes_.active()->nodeCount() > 0; };
    auto ownSelection = [this] {
        const SceneDocument *doc = editableSelection();
        return doc && doc->selected > 0; // not the root
    };
    commands_.add({"scene.new", "New scene...", ImGuiMod_Ctrl | ImGuiKey_N, false,
                   [this] { addDialog_.open(AddNodeDialog::Purpose::NewScene); },
                   [this] { return project_.isOpen(); }});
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
    // Lock and group (editor/document/canvas_flags.h): the selected nodes of this scene; each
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
        const std::vector<int> siblings = doc->childrenOf(doc->parentOf(doc->selected));
        const auto at = std::find(siblings.begin(), siblings.end(), doc->selected);
        const int place = at == siblings.end() ? -1 : int(at - siblings.begin()) + step;
        return place >= 0 && place < int(siblings.size()) ? place : -1;
    };
    commands_.add({"node.moveUp", "Move up", ImGuiMod_Ctrl | ImGuiKey_UpArrow, false,
                   [this, siblingPlace] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<MoveNodeCommand>(doc->selected, doc->parentOf(doc->selected),
                                                                      siblingPlace(-1)));
                   },
                   [siblingPlace] { return siblingPlace(-1) >= 0; }});
    commands_.add({"node.moveDown", "Move down", ImGuiMod_Ctrl | ImGuiKey_DownArrow, false,
                   [this, siblingPlace] {
                       SceneDocument *doc = editableSelection();
                       doc->execute(std::make_unique<MoveNodeCommand>(doc->selected, doc->parentOf(doc->selected),
                                                                      siblingPlace(1)));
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
    commands_.add({"edit.codeEditor", "Code editor command...", ImGuiKey_None, false,
                   [this] {
                       codeEditorDraft_ = codeEditorCommand();
                       codeEditorDialogOpening_ = true;
                   },
                   {}});
    commands_.add({"view.commandPalette", "Command palette", ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, true,
                   [this] { palette_.open(); }, {}});
    commands_.add({"view.resetLayout", "Reset panel layout", ImGuiKey_None, false, [this] { resetLayout_ = true; }, {}});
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
                       runner_.stop();
                   },
                   [this] { return runner_.state() != GameRunner::State::Idle || pendingPlay_.has_value(); }});
    commands_.add({"play.onPc", "Play on the PC host", ImGuiKey_None, false,
                   [this] {
                       settings_.setPlayOnDs(false);
                       settings_.save();
                   },
                   {}});
    commands_.add({"play.onDs", "Play in the emulator", ImGuiKey_None, false,
                   [this] {
                       settings_.setPlayOnDs(true);
                       settings_.save();
                   },
                   {}});
    commands_.add({"project.export", "Export ROM...", ImGuiKey_None, false, [this] { chooseExportFolder(); },
                   [this] { return project_.isOpen() && runner_.state() == GameRunner::State::Idle; }});
    commands_.add({"play.emulator", "Emulator path...", ImGuiKey_None, false, [this] { chooseEmulator(); }, {}});
    commands_.add({"help.docs", "Docs", ImGuiKey_F1, true, [this] { showDocs(); }, {}});
    commands_.add({"project.settings", "Project settings...", ImGuiKey_None, false,
                   [this] { projectSettings_.open(project_.folder()); }, [this] { return project_.isOpen(); }});
    commands_.add({"project.rescan", "Rescan the project's scenes", ImGuiKey_None, false,
                   [this] {
                       project_.rescan();
                       loadAssets();
                   },
                   [this] { return project_.isOpen(); }});
}

// --- Projects and scenes -----------------------------------------------------------------------

void EditorApp::openProject(const std::string &folder)
{
    if (scenes_.anyDirty())
    {
        log_.warning("Save or close the open scenes before opening another project.");
        return;
    }
    EditorProject project;
    std::string error;
    if (!project.open(folder, error))
    {
        log_.error(error);
        settings_.removeRecentProject(folder);
        return;
    }
    while (scenes_.count() > 0)
        closeScene(scenes_.at(0));
    project_ = project;
    settings_.addRecentProject(project_.folder());
    settings_.save();
    log_.info("Opened " + project_.settings().title + " (" + project_.folder() + ")");
    loadAssets();
    registry_.watch(project_.folder(), editorBuiltAt());
    watcher_.watch(project_.folder());
    if (!project_.settings().startScene.empty())
        openScene(project_.settings().startScene);
}

void EditorApp::loadAssets()
{
    ++typesVersion_; // the warnings follow the new types and assets
    if (canvas_.dragging())
        canvas_.cancelDrag(*preview_);
    preview_->unload(); // its nodes use the old assets
    previewDoc_ = nullptr;
    canvasTextures_->clear();
    std::vector<std::string> messages;
    assets_.load(project_.folder(), engineFolder_, messages);
    for (const std::string &m : messages)
        log_.warning(m);
    refreshChoices();
}

void EditorApp::reloadTypes()
{
    ++typesVersion_; // the warnings follow the new types
    if (canvas_.dragging())
        canvas_.cancelDrag(*preview_);
    preview_->unload(); // game types convert to their engine bases by the table being replaced
    previewDoc_ = nullptr;
    std::vector<std::string> messages;
    assets_.loadTypes(project_.folder(), engineFolder_, messages);
    for (const std::string &m : messages)
        log_.warning(m);
}

void EditorApp::pollRegistry()
{
    std::string output;
    switch (registry_.poll(output))
    {
    case RegistryRefresh::Event::None:
        break;
    case RegistryRefresh::Event::Started:
        log_.info(std::string(registry_.startedForEngine() ? "The engine is newer than the game's list of types"
                                                           : "Source changed") +
                  ": updating the game's types (" + RegistryRefresh::command() + ")");
        break;
    case RegistryRefresh::Event::Succeeded:
        problemsPanel_.set("Types", parseBuildProblems(output));
        reloadTypes();
        log_.info("Game types updated");
        break;
    case RegistryRefresh::Event::Failed:
    {
        // The compiler's messages, one per line; errors first in the log's colours.
        log_.error("The game's types couldn't be updated: " + RegistryRefresh::command() + " failed");
        problemsPanel_.set("Types", parseBuildProblems(output));
        size_t from = 0;
        while (from < output.size())
        {
            size_t end = output.find('\n', from);
            if (end == std::string::npos)
                end = output.size();
            std::string line = output.substr(from, end - from);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.find("error") != std::string::npos)
                log_.error(line);
            else if (!line.empty())
                log_.info(line);
            from = end + 1;
        }
        break;
    }
    }
    inspector_.updating = registry_.running();
}

std::optional<std::string> EditorApp::sceneText(const std::string &name)
{
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).sceneName() == name)
            return scenes_.at(i).text();
    std::ifstream in(utf8Path(project_.scenePath(name)), std::ios::binary);
    if (in)
    {
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    }
    return assets_.mapScene(name);
}

void EditorApp::refreshChoices()
{
    InspectorChoices c;
    for (const Texture *t = Texture::first(); t; t = t->next())
        c.textures.push_back(t->name());
    std::sort(c.textures.begin(), c.textures.end());
    c.fonts = assets_.fontNames();
    std::sort(c.fonts.begin(), c.fonts.end());
    c.sounds = assets_.soundNames();
    c.scenes = project_.sceneNames();
    for (const std::string &m : assets_.mapSceneNames())
        c.scenes.push_back(m);
    c.tileMaps = assets_.mapLayerNames();
    c.layerNames = project_.settings().collisionLayers;
    // The project's screen plan's layers (a scene with its own plan has its own: the inspector).
    const ScreenPlanSpec plan = project_.settings().hasScreenPlan ? project_.settings().screenPlan : ScreenPlanSpec{};
    for (int bg = 0; bg < BG_COUNT; bg++)
        if (!plan.names[bg].empty())
            c.screenLayers.push_back(plan.names[bg]);
    inspectorChoices_ = std::move(c);
}

void EditorApp::closeScene(SceneDocument &doc)
{
    if (previewDoc_ == &doc)
    {
        if (canvas_.dragging())
            canvas_.cancelDrag(*preview_);
        preview_->unload();
        previewDoc_ = nullptr;
    }
    canvas_.forget(doc);
    scenes_.close(doc);
}

// The preview shows the active scene as it is now: rebuilt when another scene becomes
// active or the scene changes (each command, undo, redo).
void EditorApp::syncPreview()
{
    SceneDocument *doc = scenes_.active();
    if (doc == previewDoc_ && (!doc || doc->revision() == previewRevision_))
        return;
    if (canvas_.dragging())
        canvas_.cancelDrag(*preview_);
    previewDoc_ = doc;
    if (!doc)
    {
        preview_->unload();
        previewProblems_.clear();
        return;
    }
    previewRevision_ = doc->revision();

    auto sources = [this](const std::string &name) { return sceneText(name); };
    std::vector<std::string> names = project_.sceneNames();
    for (const std::string &m : assets_.mapSceneNames())
        names.push_back(m);
    std::vector<std::string> problems;
    preview_->rebuild(doc->sceneName(), doc->text(), assets_, names, sources, problems);
    if (problems != previewProblems_)
        for (const std::string &p : problems)
            log_.warning(doc->sceneName() + ": " + p);
    previewProblems_ = problems;
    syncAlongside(true);
}

void EditorApp::syncAlongside(bool force)
{
    SceneDocument *doc = scenes_.active();
    const bool single = doc && SetSceneSettingsCommand::read(doc->file()).layout == SceneLayout::Single;
    const std::string wanted = single ? settings_.alongsideScene(project_.folder(), doc->sceneName()) : "";
    if (!force && wanted == alongsideChoice_.chosen)
        return;
    alongsideChoice_.chosen = wanted;
    alongsideChoice_.preview = nullptr;
    alongsideChoice_.choices.clear();
    alongside_->unload();

    // The project's one-screen scenes: the choices here, and for the second start scene.
    for (const std::string &name : project_.sceneNames())
        if (std::optional<std::string> text = sceneText(name))
        {
            SceneFile file;
            std::string error;
            if (readSceneFile(*text, file, error) && SetSceneSettingsCommand::read(file).layout == SceneLayout::Single)
                alongsideChoice_.choices.push_back(name);
        }
    if (!single || wanted.empty() || wanted == doc->sceneName())
        return;
    const std::optional<std::string> text = sceneText(wanted);
    if (!text)
        return;
    // On the engine the active scene doesn't use; its problems are its own tab's to show.
    auto sources = [this](const std::string &name) { return sceneText(name); };
    std::vector<std::string> names = project_.sceneNames(), problems;
    const Engine other = preview_->tree().engine() == Engine::Main ? Engine::Sub : Engine::Main;
    alongside_->rebuild(wanted, *text, assets_, names, sources, problems, other);
    if (alongside_->root())
        alongsideChoice_.preview = alongside_.get();
}

SceneDocument *EditorApp::editableSelection()
{
    SceneDocument *doc = scenes_.active();
    if (!doc || doc->selected < 0 || doc->selected >= doc->nodeCount() || !doc->selectedInner.empty())
        return nullptr; // nothing, or a node inside an instance (its own scene's to change)
    return doc;
}

std::string EditorApp::newSceneProblem(const std::string &name) const
{
    if (name.empty())
        return "a scene needs a name";
    for (char ch : name)
        if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_')
            return "letters, digits and _ only";
    const std::vector<std::string> &scenes = project_.sceneNames();
    const std::vector<std::string> maps = assets_.mapSceneNames();
    if (std::find(scenes.begin(), scenes.end(), name) != scenes.end() ||
        std::find(maps.begin(), maps.end(), name) != maps.end())
        return "there is a scene called '" + name + "'";
    return "";
}

// A new file scenes/NAME.scene.json with one node, its root, then open it.
void EditorApp::createScene(const std::string &name, const std::string &rootType)
{
    SceneFile file;
    SceneFileEntry root;
    root.value = OrderedJson{{"name", assetNodeName(name)}, {"type", rootType}};
    file.nodes.push_back(root);
    const std::string path = project_.scenePath(name);
    std::error_code ec;
    std::filesystem::create_directories(utf8Path(project_.folder() + "/scenes"), ec);
    {
        std::ofstream out(utf8Path(path), std::ios::binary);
        out << writeSceneFile(file);
        if (!out)
        {
            log_.error(path + ": can't write it");
            return;
        }
    }
    log_.info("Created " + path);
    project_.rescan();
    refreshChoices();
    openScene(name);
}

void EditorApp::drawSaveBranchDialog()
{
    const char *POPUP = "Save branch as scene";
    if (saveBranchOpening_)
    {
        ImGui::OpenPopup(POPUP);
        saveBranchOpening_ = false;
    }
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    SceneDocument *doc = editableSelection();
    if (!doc || doc->selected <= 0)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::Text("%s and its children become a scene; the node becomes an instance of it.",
                doc->nodeName(doc->selected).c_str());
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
    const bool enter = textInput("##scene", saveBranchName_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    const std::string problem = newSceneProblem(saveBranchName_);
    ImGui::TextDisabled("scenes/%s.scene.json", saveBranchName_.c_str());
    if (!problem.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", problem.c_str());
    ImGui::BeginDisabled(!problem.empty());
    bool done = false;
    if ((ImGui::Button("Save") || enter) && problem.empty())
    {
        const std::string path = project_.scenePath(saveBranchName_);
        std::ofstream out(utf8Path(path), std::ios::binary);
        out << branchSceneText(doc->file(), doc->selected);
        if (!out)
            log_.error("Couldn't write " + path);
        else
        {
            out.close();
            auto command = std::make_unique<SaveBranchAsSceneCommand>(doc->selected, saveBranchName_);
            SaveBranchAsSceneCommand *c = command.get();
            doc->execute(std::move(command));
            log_.info("Saved the branch as " + saveBranchName_ + " (" + path + ")");
            if (c->droppedConnections() > 0)
                log_.warning(std::to_string(c->droppedConnections()) +
                             " connection(s) from this scene to nodes inside the branch were dropped: connect them in " +
                             saveBranchName_ + " or to its root");
            project_.rescan();
            refreshChoices();
        }
        done = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || done)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void EditorApp::drawNodeDialogs()
{
    drawSaveBranchDialog();
    SceneDocument *doc = scenes_.active();
    auto problem = [this](const std::string &name) { return newSceneProblem(name); };
    if (std::optional<AddNodeChoice> choice = addDialog_.draw(assets_.catalog(), problem))
    {
        if (choice->reparent)
        {
            if (SceneDocument *own = editableSelection())
                own->execute(std::make_unique<ReparentToNewNodeCommand>(
                    own->selection(), OrderedJson{{"name", choice->type}, {"type", choice->type}}));
        }
        else if (choice->changeType)
        {
            if (SceneDocument *own = editableSelection(); own && own->nodeType(own->selected) != choice->type)
                own->execute(std::make_unique<SetNodeTypeCommand>(own->selected, choice->type));
        }
        else if (!choice->sceneName.empty())
            createScene(choice->sceneName, choice->type);
        else if (doc && doc->nodeCount() > 0)
            // Under the selection (an instance's insides: under the instance), named after its type.
            doc->execute(std::make_unique<AddNodeCommand>(
                std::max(doc->selected, 0), OrderedJson{{"name", choice->type}, {"type", choice->type}}));
    }
    if (std::optional<AttachScriptChoice> choice =
            attachDialog_.draw([this](const AttachScriptChoice &c) { return attachProblem(c); }))
        attachScript(*choice);
    const std::string open = doc ? doc->sceneName() : "";
    if (std::optional<std::string> scene = instanceDialog_.draw(project_.sceneNames(), assets_.mapSceneNames(), open))
        if (doc && doc->nodeCount() > 0)
            doc->execute(std::make_unique<AddNodeCommand>(std::max(doc->selected, 0),
                                                          OrderedJson{{"name", assetNodeName(*scene)}, {"instance", *scene}}));
}

// --- Scripts and the code editor ------------------------------------------------------------------

const CatalogType *EditorApp::selectedScript()
{
    const SceneDocument *doc = scenes_.active();
    if (!doc || doc->selected < 0 || doc->selected >= doc->nodeCount())
        return nullptr;
    const SceneTextSource sources = [this](const std::string &name) { return sceneText(name); };
    const NodeValues values = resolveNodeValues(doc->file(), doc->selected, doc->selectedInner, sources);
    const CatalogType *type = assets_.catalog().find(values.type);
    return type && type->game && !type->file.empty() ? type : nullptr;
}

std::string EditorApp::projectPath(const std::string &path) const
{
    std::filesystem::path p = utf8Path(path);
    if (p.is_relative())
        p = utf8Path(project_.folder()) / p;
    return utf8Text(p.lexically_normal());
}

std::string EditorApp::codeEditorCommand() const
{
    return settings_.codeEditorCommand().empty() ? CodeEditor::DEFAULT_COMMAND : settings_.codeEditorCommand();
}

void EditorApp::openScript(const CatalogType &type)
{
    codeEditor_.open(codeEditorCommand(), {{projectPath(type.file), std::max(type.line, 1)}});
}

std::string EditorApp::attachProblem(const AttachScriptChoice &choice) const
{
    const TypeCatalog &catalog = assets_.catalog();
    if (std::string p = scriptClassProblem(choice.className, catalog); !p.empty())
        return p;
    const CatalogType *base = catalog.find(choice.base);
    if (!base)
        return "there is no type called '" + choice.base + "'";
    if (!base->constructible)
        return choice.base + " is abstract: derive from one of its kinds";
    if (std::string p = scriptFolderProblem(choice.folder); !p.empty())
        return "folder: " + p;
    std::string problem;
    if (scriptBaseInclude(*base, choice.folder, problem).empty())
        return problem;
    const ScriptFiles files = scriptFiles(choice.className, choice.base, "", choice.folder);
    std::error_code ec;
    if (std::filesystem::exists(utf8Path(projectPath(files.headerPath)), ec))
        return files.headerPath + " already exists";
    return "";
}

// Writes the class, gives the selected node its type, and opens the file. The source
// watcher (registry_refresh.h) sees the new file and builds the game's types; until
// then the type is known by its name and base only.
void EditorApp::attachScript(const AttachScriptChoice &choice)
{
    SceneDocument *doc = editableSelection();
    const CatalogType *base = assets_.catalog().find(choice.base);
    if (!doc || !base || !attachProblem(choice).empty())
        return;
    std::string problem;
    const std::string include = scriptBaseInclude(*base, choice.folder, problem);
    const ScriptFiles files = scriptFiles(choice.className, choice.base, include, choice.folder);
    std::error_code ec;
    std::filesystem::create_directories(utf8Path(projectPath(choice.folder)), ec);
    {
        std::ofstream out(utf8Path(projectPath(files.headerPath)), std::ios::binary);
        out << files.header;
        if (!out)
        {
            log_.error(projectPath(files.headerPath) + ": can't write it");
            return;
        }
    }
    log_.info("Created " + files.headerPath);
    assets_.addPendingType(choice.className, choice.base, files.headerPath, files.classLine);
    doc->execute(std::make_unique<SetNodeTypeCommand>(doc->selected, choice.className));
    codeEditor_.open(codeEditorCommand(), {{projectPath(files.headerPath), files.readyLine}});
}

void EditorApp::fileAction(const FileSystemAction &action, std::string &openScene)
{
    using Kind = FileSystemAction::Kind;
    const std::string path = projectPath(action.path);
    switch (action.kind)
    {
    case Kind::OpenScene: openScene = action.name; break;
    case Kind::OpenScript: codeEditor_.open(codeEditorCommand(), {{path, 1}}); break;
    case Kind::OpenExternal: openExternally(path); break;
    case Kind::ShowInFolder:
    {
        std::error_code ec;
        const bool folder = std::filesystem::is_directory(utf8Path(path), ec);
        openExternally(folder ? path : utf8Text(utf8Path(path).parent_path()));
        break;
    }
    case Kind::NewFolder:
    {
        std::string error;
        const std::string made = makeProjectFolder(project_.folder(), action.path, action.name, error);
        if (made.empty())
            log_.warning("New folder: " + error);
        else
            fileSystem_.reveal(made);
        break;
    }
    case Kind::NewChipSound:
    {
        // A blip to start from (the Inspector's chip sound editor makes the rest).
        const std::string relative = action.path + "/" + action.name + ".sfx.json";
        const std::filesystem::path file = utf8Path(projectPath(relative));
        std::error_code ec;
        if (std::filesystem::exists(file, ec))
        {
            log_.warning("New chip sound: " + relative + " exists already.");
            break;
        }
        std::filesystem::create_directories(file.parent_path(), ec);
        std::ofstream out(file, std::ios::binary);
        out << writeChipSound(chipPreset(ChipPreset::Blip, uint32_t(SDL_GetTicks()) | 1));
        out.close();
        if (!out)
            log_.warning("New chip sound: can't write " + relative);
        else
            fileSystem_.reveal(relative);
        break;
    }
    case Kind::Rename:
    case Kind::Move:
    {
        const size_t slash = action.path.rfind('/');
        const std::string folder = slash == std::string::npos ? "" : action.path.substr(0, slash);
        const std::string name = action.path.substr(slash == std::string::npos ? 0 : slash + 1);
        const std::string to = action.kind == Kind::Rename ? (folder.empty() ? action.name : folder + "/" + action.name)
                                                           : (action.name.empty() ? name : action.name + "/" + name);
        moveFile(action.path, to, action.kind == Kind::Rename);
        break;
    }
    case Kind::Delete:
    {
        if (SceneDocument *doc = openSceneIn(action.path))
        {
            log_.warning("Close " + doc->sceneName() + " before deleting its file.");
            break;
        }
        std::string error;
        if (moveToRecycleBin(path, error))
            log_.info(std::string(hasRecycleBin() ? "Moved to the Recycle Bin: " : "Deleted ") + action.path);
        else
            log_.warning("Delete " + action.path + ": " + error);
        fileSystem_.rescan();
        break;
    }
    }
}

SceneDocument *EditorApp::openSceneIn(const std::string &path)
{
    const std::string whole = projectPath(path);
    for (int i = 0; i < scenes_.count(); i++)
    {
        const std::string &p = scenes_.at(i).path();
        if (p == whole || p.rfind(whole + "/", 0) == 0)
            return &scenes_.at(i);
    }
    return nullptr;
}

void EditorApp::moveFile(const std::string &from, const std::string &to, bool rename)
{
    if (SceneDocument *doc = openSceneIn(from))
    {
        log_.warning("Close " + doc->sceneName() + " before renaming or moving its file.");
        return;
    }
    // Renaming only the case (Robot.png -> robot.png) or to the same place: nothing to do.
    std::string error;
    const size_t slash = to.rfind('/');
    const std::string toName = to.substr(slash == std::string::npos ? 0 : slash + 1);
    const std::string toFolder = slash == std::string::npos ? "" : to.substr(0, slash);
    const std::string done = rename ? renameProjectEntry(project_.folder(), from, toName, error)
                                    : moveProjectEntry(project_.folder(), from, toFolder, error);
    if (done.empty())
    {
        log_.warning(from + ": " + error);
        return;
    }
    log_.info((rename ? "Renamed " : "Moved ") + from + " to " + done);
    // The scenes that name its assets follow (Godot does the same).
    const std::vector<AssetRename> renames = assetRenames(project_.folder(), from, done);
    if (!renames.empty())
    {
        AssetProperties properties;
        for (const CatalogType &t : assets_.catalog().types())
            for (const CatalogMember &m : t.properties)
                if (m.type == "Texture" || m.type == "Sound" || m.type == "Font" || m.type == "Scene" || m.type == "TileMap")
                    properties[m.type].insert(m.name);
        for (int i = 0; i < scenes_.count(); i++)
            if (scenes_.at(i).isDirty())
                log_.warning(scenes_.at(i).sceneName() + " has unsaved changes: if it names " + renames.front().from +
                             ", save it and rename again, or fix it by hand");
        for (const std::string &scene : renameInScenes(project_.folder(), renames, properties))
            log_.info("Updated " + scene + " (it named " + renames.front().from + (renames.size() > 1 ? " ..." : "") + ")");
        for (const std::string &quote : sourcesQuoting(project_.folder(), renames))
            log_.warning(quote + ": game code isn't changed, update it by hand");
        if (std::any_of(renames.begin(), renames.end(), [](const AssetRename &r) { return r.kind == ProjectFileKind::Scene; }))
            project_.rescan();
    }
    fileSystem_.reveal(done);
}

// --- Files dropped from the file manager ---------------------------------------------------------

void EditorApp::dropEvent(const SDL_Event &event)
{
    switch (event.type)
    {
    case SDL_EVENT_DROP_BEGIN:
        droppedFiles_.clear();
        fileSystem_.setOsDragPoint(ImVec2(event.drop.x, event.drop.y));
        break;
    case SDL_EVENT_DROP_POSITION:
        fileSystem_.setOsDragPoint(ImVec2(event.drop.x, event.drop.y));
        break;
    case SDL_EVENT_DROP_FILE:
        if (event.drop.data)
            droppedFiles_.push_back(event.drop.data);
        dropPoint_ = ImVec2(event.drop.x, event.drop.y);
        break;
    case SDL_EVENT_DROP_COMPLETE: // also when the drag leaves the window, with no files
        fileSystem_.setOsDragPoint(std::nullopt);
        if (!droppedFiles_.empty())
            importDropped();
        droppedFiles_.clear();
        break;
    default: break;
    }
}

void EditorApp::importDropped()
{
    if (!project_.isOpen())
    {
        log_.warning("Open a project before dropping files on the editor.");
        return;
    }
    const FileImportResult r = importFiles(project_.folder(), droppedFiles_, fileSystem_.dropFolderAt(dropPoint_));
    for (const std::string &path : r.copied)
        log_.info("Imported " + path);
    for (const std::string &n : r.notes)
        log_.info(n);
    for (const std::string &e : r.errors)
        log_.warning(e);
    if (r.copied.empty())
        return;
    // New art, sounds, fonts and maps: the preview's assets and the inspector's choices
    // (a new source file is the registry watcher's).
    project_.rescan();
    loadAssets();
    fileSystem_.reveal(r.copied.front());
}

void EditorApp::openExternally(const std::string &path)
{
    // A file URL: '/' separators, spaces and other unsafe characters escaped.
    std::string url = "file:///";
    for (const char8_t ch : utf8Path(path).generic_u8string())
    {
        const auto c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c >= 0x80 || std::strchr("/:._-~", c))
            url += char(c);
        else
        {
            static const char HEX[] = "0123456789ABCDEF";
            url += '%';
            url += HEX[c >> 4];
            url += HEX[c & 15];
        }
    }
    if (!SDL_OpenURL(url.c_str()))
        log_.error(path + ": can't open it (" + SDL_GetError() + ")");
}

void EditorApp::openQuickOpen()
{
    std::vector<QuickOpenEntry> entries;
    for (const std::string &scene : project_.sceneNames())
        entries.push_back({scene, scene, false});
    std::error_code ec;
    const std::filesystem::path source = utf8Path(project_.folder() + "/source");
    std::vector<QuickOpenEntry> scripts;
    for (std::filesystem::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string ext = it->path().extension().string();
        if (it->is_regular_file(ec) && (ext == ".h" || ext == ".hpp" || ext == ".cpp" || ext == ".cc"))
            scripts.push_back({utf8Text(it->path().filename()),
                               utf8Text(it->path().lexically_relative(utf8Path(project_.folder())).generic_string()),
                               true});
    }
    std::sort(scripts.begin(), scripts.end(), [](const QuickOpenEntry &a, const QuickOpenEntry &b) { return a.path < b.path; });
    entries.insert(entries.end(), scripts.begin(), scripts.end());
    quickOpen_.open(std::move(entries));
}

void EditorApp::drawCodeEditorDialog()
{
    const char *POPUP = "Code editor command";
    if (codeEditorDialogOpening_)
    {
        ImGui::OpenPopup(POPUP);
        codeEditorDialogOpening_ = false;
    }
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.15f},
                            ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowSize({std::min(ImGui::GetFontSize() * 43, vp->WorkSize.x * 0.8f), 0});
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize))
        return;
    const ImVec4 muted = ImGui::ColorConvertU32ToFloat4(monitor_style::MUTED);
    ImGui::TextWrapped("The command that opens a source file at a line: {file} and {line} are filled in.");
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    textInput("##command", codeEditorDraft_, ImGuiInputTextFlags_AutoSelectAll, CodeEditor::DEFAULT_COMMAND);
    ImGui::TextColored(muted, "VS Code: %s", CodeEditor::DEFAULT_COMMAND);
    ImGui::TextColored(muted, "Sublime Text: subl {file}:{line}    Notepad++: notepad++ -n{line} {file}");
    bool done = false;
    if (ImGui::Button("Save") || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))
    {
        // Empty, or the default: the default (so a later change of default reaches it).
        settings_.setCodeEditorCommand(codeEditorDraft_ == CodeEditor::DEFAULT_COMMAND ? "" : codeEditorDraft_);
        settings_.save();
        done = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || done)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void EditorApp::chooseProjectFolder()
{
    auto answer = [](void *self, const char *const *files, int) {
        auto *app = static_cast<EditorApp *>(self);
        std::lock_guard<std::mutex> lock(app->dialogMutex_);
        if (files && files[0])
            app->chosenFolder_ = files[0];
    };
    const std::string start = project_.isOpen() ? project_.folder() : "";
    SDL_ShowOpenFolderDialog(answer, this, window_, start.empty() ? nullptr : start.c_str(), false);
}

void EditorApp::pollDialogs()
{
    std::optional<std::string> folder;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        folder.swap(chosenFolder_);
    }
    if (folder)
        openProject(*folder);
    std::optional<std::string> emulator;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        emulator.swap(chosenEmulator_);
    }
    std::optional<std::string> exportFolder;
    {
        std::lock_guard<std::mutex> lock(dialogMutex_);
        exportFolder.swap(chosenExportFolder_);
    }
    if (exportFolder && project_.isOpen())
    {
        for (int i = 0; i < scenes_.count(); i++)
            if (scenes_.at(i).isDirty())
                saveScene(scenes_.at(i));
        PlayRequest request = playRequest(false);
        request.exportFolder = *exportFolder;
        runner_.play(request);
    }
    if (emulator)
    {
        settings_.setEmulatorPath(*emulator);
        settings_.save();
        log_.info("Play in the emulator uses " + *emulator);
    }
}

// --- Play ----------------------------------------------------------------------------------------

std::string EditorApp::emulatorPath() const
{
    if (!settings_.emulatorPath().empty())
        return settings_.emulatorPath();
    // Beside the duality folder, as tools/run.cmd expects it.
    std::string path = utf8Text((utf8Path(engineFolder_) / ".." / "melonDS.exe").lexically_normal());
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

void EditorApp::chooseEmulator()
{
    auto answer = [](void *self, const char *const *files, int) {
        auto *app = static_cast<EditorApp *>(self);
        std::lock_guard<std::mutex> lock(app->dialogMutex_);
        if (files && files[0])
            app->chosenEmulator_ = files[0];
    };
    static const SDL_DialogFileFilter filters[] = {{"Programs", "exe"}, {"All files", "*"}};
    const std::string start = emulatorPath();
    SDL_ShowOpenFileDialog(answer, this, window_, filters, 2, start.c_str(), false);
}

void EditorApp::chooseExportFolder()
{
    auto answer = [](void *self, const char *const *files, int) {
        auto *app = static_cast<EditorApp *>(self);
        std::lock_guard<std::mutex> lock(app->dialogMutex_);
        if (files && files[0])
            app->chosenExportFolder_ = files[0];
    };
    SDL_ShowOpenFolderDialog(answer, this, window_, nullptr, false);
}

PlayRequest EditorApp::playRequest(bool thisScene)
{
    PlayRequest r;
    r.target = settings_.playOnDs() ? PlayTarget::MelonDs : PlayTarget::PcHost;
    r.projectFolder = project_.folder();
    r.romName = project_.settings().name;
    if (thisScene && scenes_.active())
        r.scene = scenes_.active()->sceneName();
    r.emulator = emulatorPath();
    const PlayOptions &o = settings_.playOptions();
    if (o.shapes)
        r.hostArgs.push_back("--shapes");
    if (o.paused)
        r.hostArgs.push_back("--paused");
    if (o.monitor)
        r.hostArgs.push_back("--monitor");
    if (o.muted)
        r.hostArgs.push_back("--mute");
    if (o.scale > 0)
        r.hostArgs.insert(r.hostArgs.end(), {"--scale", std::to_string(o.scale)});
    return r;
}

void EditorApp::play(bool thisScene)
{
    if (!project_.isOpen())
        return;
    // The build reads the scene files: what is open is saved first, as Godot does.
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).isDirty())
            saveScene(scenes_.at(i));
    const PlayRequest request = playRequest(thisScene);
    if (registry_.running())
    {
        pendingPlay_ = request;
        log_.info("Play: waiting for the game's types to update");
        return;
    }
    runner_.play(request);
}

void EditorApp::pollOutsideChanges()
{
    const ProjectChanges changes = watcher_.poll();
    if (!changes.any())
        return;
    if (changes.settings)
    {
        std::string error;
        if (project_.reloadSettings(error))
            refreshChoices();
        else
            log_.warning(error);
    }
    if (!changes.scenes.empty())
    {
        for (const std::string &path : changes.scenes)
        {
            SceneDocument *doc = scenes_.find(path);
            if (!doc)
                continue;
            std::ifstream in(utf8Path(path), std::ios::binary);
            if (!in)
            {
                log_.warning(doc->sceneName() + ": its file was removed outside the editor (the tab keeps it; save to write it again)");
                continue;
            }
            std::stringstream text;
            text << in.rdbuf();
            if (text.str() == doc->text())
                continue; // the editor's own save
            if (doc->isDirty())
            {
                log_.warning(doc->sceneName() + " changed outside the editor; the tab keeps your unsaved changes "
                                                "(saving writes over the outside change)");
                continue;
            }
            std::string error;
            if (doc->load(path, error))
                log_.info("Reloaded " + doc->sceneName() + " (changed outside the editor)");
            else
                log_.warning("Couldn't reload " + doc->sceneName() + ": " + error);
        }
        project_.rescan();
        refreshChoices();
        // An instanced scene may have changed: the preview is built again.
        if (canvas_.dragging())
            canvas_.cancelDrag(*preview_);
        preview_->unload();
        previewDoc_ = nullptr;
    }
    if (changes.assets)
    {
        log_.info("Art, maps, fonts or sounds changed: converting them again");
        loadAssets();
    }
}

void EditorApp::showDocs()
{
    std::string type;
    if (SceneDocument *doc = scenes_.active(); doc && doc->selected >= 0 && doc->selected < doc->nodeCount())
        type = resolveNodeValues(doc->file(), doc->selected, doc->selectedInner,
                                 [this](const std::string &name) { return sceneText(name); })
                   .type;
    docsPanel_.show(type);
}

void EditorApp::updateSceneWarnings(SceneDocument *active, const SceneTextSource &sources)
{
    if (active == warningsDoc_ && (!active || active->revision() == warningsRevision_) &&
        typesVersion_ == warningsTypesVersion_)
        return;
    warningsDoc_ = active;
    warningsRevision_ = active ? active->revision() : 0;
    warningsTypesVersion_ = typesVersion_;
    sceneWarnings_ = active ? sceneWarnings(*active, assets_.catalog(), sources) : std::vector<std::vector<std::string>>{};
    // In Problems too, under the scene's name.
    std::vector<BuildProblem> problems;
    for (size_t i = 0; i < sceneWarnings_.size(); ++i)
        for (const std::string &w : sceneWarnings_[i])
        {
            const std::string path = active->nodePath(int(i));
            problems.push_back({false, "scenes/" + active->sceneName() + ".scene.json", 0, 0,
                                (path.empty() ? active->nodeName(0) : path) + ": " + w});
        }
    problemsPanel_.set("Scene", std::move(problems));
}

void EditorApp::drawProblems()
{
    if (std::optional<std::string> build = runner_.takeFinishedBuild())
    {
        problemsPanel_.set("Play", parseBuildProblems(*build));
        if (problemsPanel_.errorCount() > 0)
            ImGui::SetWindowFocus(ProblemsPanel::WINDOW_ID); // its tab to the front
    }
    // A layout saved before the panel existed: it joins Output's tabs the first time.
    if (const ImGuiWindow *output = ImGui::FindWindowByName("Output"); output && output->DockId)
        ImGui::SetNextWindowDockID(output->DockId, ImGuiCond_FirstUseEver);
    if (std::optional<BuildProblem> p = problemsPanel_.draw())
        openProblem(*p);
}

void EditorApp::openProblem(const BuildProblem &problem)
{
    const std::string path = buildProblemPath(project_.folder(), problem);
    const std::string scenes = project_.folder() + "/scenes/", suffix = ".scene.json";
    if (path.rfind(scenes, 0) == 0 && path.size() > scenes.size() + suffix.size() &&
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
    {
        openScene(path.substr(scenes.size(), path.size() - scenes.size() - suffix.size()));
        return;
    }
    if (!std::filesystem::exists(utf8Path(path)))
    {
        log_.warning("There is no " + path);
        return;
    }
    codeEditor_.open(codeEditorCommand(), {{path, std::max(problem.line, 1)}});
}

// Play, play this scene and stop, then the target, at the right end of the menu bar.
void EditorApp::drawPlayButtons()
{
    if (!project_.isOpen())
        return;
    const float s = iconSize();
    const ImGuiStyle &style = ImGui::GetStyle();
    const GameRunner::State state = runner_.state();
    const bool busy = state != GameRunner::State::Idle || pendingPlay_.has_value();
    const char *targetName = settings_.playOnDs() ? "Emulator" : "PC host";
    const float arrow = std::round(ImGui::GetFontSize() * 0.45f); // a small chevron, not a square button
    const float comboWidth = std::max(ImGui::CalcTextSize("PC host").x, ImGui::CalcTextSize("Emulator").x) + arrow +
                             style.FramePadding.x * 3;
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
            editor_tooltip::text("%s (%s)", c->label.c_str(), ImGui::GetKeyChordName(c->shortcut));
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
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        editor_tooltip::text("Where Play runs the game.\nEmulator: %s", emulatorPath().c_str());
    if (ImGui::BeginPopup("##target"))
    {
        // Compact rows: the checkboxes take a frame's height, roomy for a menu.
        const float px = ImGui::GetStyle().FontScaleDpi;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, std::round(2 * px)});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, std::round(1 * px)});
        if (ImGui::Selectable("PC host", !settings_.playOnDs()))
            commands_.run("play.onPc");
        if (ImGui::Selectable("Emulator", settings_.playOnDs()))
            commands_.run("play.onDs");
        ImGui::Separator();
        if (ImGui::Selectable("Emulator path..."))
            commands_.run("play.emulator");
        // The PC host's debug options: kept open while they're ticked.
        ImGui::Separator();
        ImGui::TextDisabled("On the PC host");
        PlayOptions o = settings_.playOptions();
        bool changed = editor_checkbox::draw("Collision shapes (F2)", &o.shapes);
        changed |= editor_checkbox::draw("Start paused (F6 resume, F7 step)", &o.paused);
        changed |= editor_checkbox::draw("Resource monitor (F4)", &o.monitor);
        changed |= editor_checkbox::draw("Muted", &o.muted);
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


void EditorApp::openScene(const std::string &sceneName)
{
    std::string error;
    SceneDocument *doc = scenes_.open(project_.scenePath(sceneName), error);
    if (!doc)
    {
        log_.error(error);
        return;
    }
    focusScene_ = doc;
}

void EditorApp::saveScene(SceneDocument &doc)
{
    if (!doc.isDirty())
        return;
    std::string error;
    if (doc.save(error))
        log_.info("Saved " + doc.path());
    else
        log_.error(error);
}

void EditorApp::requestClose(SceneDocument &doc)
{
    if (!doc.isDirty())
    {
        closeScene(doc);
        return;
    }
    closing_.push_back(&doc);
}

void EditorApp::requestQuit()
{
    if (!closing_.empty())
        return; // already asking
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).isDirty())
            closing_.push_back(&scenes_.at(i));
    if (closing_.empty())
        running_ = false;
    else
        quitAfterClosing_ = true;
}

// --- Drawing ---------------------------------------------------------------------------------------

void EditorApp::frame()
{
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    commands_.handleShortcuts();
    // One build at a time in the game's folder: the types update waits for Play's build,
    // and Play for a types update.
    if (project_.isOpen() && runner_.state() != GameRunner::State::Building)
        pollRegistry();
    if (pendingPlay_ && !registry_.running())
    {
        runner_.play(*pendingPlay_);
        pendingPlay_.reset();
    }
    runner_.poll(log_);
    if (project_.isOpen())
        pollOutsideChanges();
    for (const std::string &e : codeEditor_.poll())
        log_.error(e);

    const ImGuiID dockspace = ImGui::GetID("editor dockspace");
    if (resetLayout_)
    {
        buildDefaultLayout(dockspace);
        resetLayout_ = false;
    }
    drawMenus();
    // A gap between the menu bar and the panels' tabs: the menu bar took its height from the
    // viewport's work area (for the next frame); this takes a little more.
    static_cast<ImGuiViewportP *>(ImGui::GetMainViewport())->BuildWorkInsetMin.y +=
        std::round(6 * ImGui::GetStyle().FontScaleDpi);
    ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
    const ImGuiDockNode *central = ImGui::DockBuilderGetCentralNode(dockspace);

    SceneDocument *active = scenes_.active();
    const SceneTextSource sources = [this](const std::string &name) { return sceneText(name); };
    updateSceneWarnings(active, sources);
    treePanel_.warnings = active ? &sceneWarnings_ : nullptr;
    inspector_.warnings.clear();
    if (active && active->selected >= 0 && active->selected < int(sceneWarnings_.size()))
        inspector_.warnings = sceneWarnings_[size_t(active->selected)];
    std::string open = treePanel_.draw(active, log_, commands_, sources, project_.sceneNames(), assets_.catalog());
    // The inspector: the node selection, or the file clicked in the FileSystem panel since.
    if (active && (active != inspectedDoc_ || active->selections != inspectedSelections_))
        inspectFile_ = false;
    inspectedDoc_ = active;
    inspectedSelections_ = active ? active->selections : 0;
    const ProjectFileEntry *inspectedFile = inspectFile_ ? fileSystem_.selectedEntry() : nullptr;
    if (inspectedFile)
    {
        ImGui::Begin("Inspector");
        if (std::optional<FileSystemAction> file = assetInspector_.draw(
                *inspectedFile, projectPath(inspectedFile->path), assets_, *canvasTextures_, assetAudio_))
            fileAction(*file, open);
        outlineFocusedPanel();
        ImGui::End();
    }
    else
        inspector_.draw(active, assets_.catalog(), inspectorChoices_, sources, fonts_.sansBold);
    // Signals: a tab beside the Inspector (it joins the Inspector's tabs the first time).
    if (const ImGuiWindow *inspector = ImGui::FindWindowByName("Inspector"); inspector && inspector->DockId)
        ImGui::SetNextWindowDockID(inspector->DockId, ImGuiCond_FirstUseEver);
    if (std::optional<SignalsPanelOpen> code = signalsPanel_.draw(active, assets_.catalog(), sources))
        codeEditor_.open(codeEditorCommand(), {{projectPath(code->file), code->line}});
    if (inspector_.openScript)
    {
        inspector_.openScript = false;
        commands_.run("node.openScript");
    }
    if (std::optional<FileSystemAction> file = fileSystem_.draw(project_, active ? active->sceneName() : ""))
        fileAction(*file, open);
    if (fileSystem_.takeClicked())
        inspectFile_ = true;
    outputPanel_.draw(log_);
    drawProblems();
    if (std::optional<std::string> page = docsPanel_.draw(assets_.catalog(), central ? central->ID : dockspace))
        openExternally(engineFolder_ + "/docs/" + *page);
    if (project_.isOpen())
    {
        std::vector<std::string> startScenes = project_.sceneNames();
        for (const std::string &m : assets_.mapSceneNames())
            startScenes.push_back(m);
        std::sort(startScenes.begin(), startScenes.end());
        if (projectSettings_.draw(startScenes, alongsideChoice_.choices, log_))
        {
            std::string error;
            if (!project_.reloadSettings(error))
                log_.error(error);
            refreshChoices(); // the collision layers' names
        }
    }
    syncPreview();
    drawSceneTabs(central ? central->ID : dockspace);
    canvasTextures_->endFrame();
    if (!open.empty())
        openScene(open);

    palette_.draw(commands_);
    drawNodeDialogs();
    drawCodeEditorDialog();
    if (std::optional<QuickOpenEntry> chosen = quickOpen_.draw())
    {
        if (chosen->script)
            codeEditor_.open(codeEditorCommand(), {{projectPath(chosen->path), 1}});
        else
            openScene(chosen->path);
    }
    drawUnsavedDialog();
    updateWindowTitle();

    ImGui::Render();
    const ImVec4 bg = ImGui::ColorConvertU32ToFloat4(monitor_style::BG);
    SDL_SetRenderDrawColorFloat(renderer_, bg.x, bg.y, bg.z, 1.0f);
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
    SDL_RenderPresent(renderer_);
}

// Scene tree and FileSystem on the left, the inspector on the right, the output
// below, scenes in the middle (docs/editor-plan.md, section 3).
void EditorApp::buildDefaultLayout(ImGuiID dockspace)
{
    const ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, vp->WorkSize);
    ImGuiID centre = dockspace, left, right, bottom, leftBottom;
    left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.20f, nullptr, &centre);
    right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.32f, nullptr, &centre);
    bottom = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.24f, nullptr, &centre);
    leftBottom = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.40f, nullptr, &left);
    ImGui::DockBuilderDockWindow("Scene", left);
    ImGui::DockBuilderDockWindow("FileSystem", leftBottom);
    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow(SignalsPanel::WINDOW_ID, right);
    ImGui::DockBuilderDockWindow("Output", bottom);
    ImGui::DockBuilderDockWindow(ProblemsPanel::WINDOW_ID, bottom);
    for (int i = 0; i < scenes_.count(); i++) // the open scenes' tabs, in the middle again
        ImGui::DockBuilderDockWindow((scenes_.at(i).sceneName() + "###" + scenes_.at(i).path()).c_str(), centre);
    ImGui::DockBuilderFinish(dockspace);
}

void EditorApp::drawMenus()
{
    const MenuSpacing spacing;
    if (!ImGui::BeginMainMenuBar())
        return;
    if (ImGui::BeginMenu("File"))
    {
        commands_.menuItem("scene.new");
        commands_.menuItem("file.quickOpen");
        commands_.menuItem("file.openProject");
        if (ImGui::BeginMenu("Recent projects", !settings_.recentProjects().empty()))
        {
            const std::vector<std::string> recent = settings_.recentProjects(); // openProject changes the list
            for (const std::string &folder : recent)
                if (ImGui::MenuItem(folder.c_str()))
                    openProject(folder);
            ImGui::EndMenu();
        }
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
        commands_.menuItem("edit.codeEditor");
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
        commands_.menuItem("project.rescan");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help"))
    {
        commands_.menuItem("help.docs");
        ImGui::EndMenu();
    }
    drawPlayButtons();
    ImGui::EndMainMenuBar();
}

// One window per open scene, docked together in the middle: ImGui shows them as tabs,
// each with the canvas. The preview holds one scene, the active one: a tab visible beside
// it (split docking) asks for a click.
void EditorApp::drawSceneTabs(ImGuiID centralNode)
{
    std::vector<SceneDocument *> toClose;
    for (int i = 0; i < scenes_.count(); i++)
    {
        SceneDocument &doc = scenes_.at(i);
        const std::string title = doc.sceneName() + "###" + doc.path();
        ImGui::SetNextWindowDockID(centralNode, ImGuiCond_FirstUseEver);
        if (focusScene_ == &doc)
        {
            ImGui::SetNextWindowFocus();
            focusScene_ = nullptr;
        }
        bool open = true;
        const ImGuiWindowFlags flags = doc.isDirty() ? ImGuiWindowFlags_UnsavedDocument : 0;
        const bool visible = ImGui::Begin(title.c_str(), &open, flags);
        if (visible && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
            scenes_.activate(doc);
        if (visible)
        {
            if (&doc == previewDoc_)
            {
                canvas_.draw(doc, *preview_, *canvasTextures_, previewProblems_, fonts_.mono, alongsideChoice_);
                if (std::optional<std::string> beside = canvas_.takeAlongsideChoice())
                {
                    settings_.setAlongsideScene(project_.folder(), doc.sceneName(), *beside);
                    settings_.save();
                    syncAlongside(true);
                }
            }
            else
                ImGui::TextDisabled("Click to show this scene (the canvas shows one scene at a time).");
            outlineFocusedPanel();
        }
        ImGui::End();
        if (!open)
            toClose.push_back(&doc);
    }
    for (SceneDocument *doc : toClose)
        requestClose(*doc);
}

// "Save changes?" for each scene waiting in closing_, one at a time.
void EditorApp::drawUnsavedDialog()
{
    if (closing_.empty())
        return;
    const char *POPUP = "Unsaved changes";
    if (!ImGui::IsPopupOpen(POPUP))
        ImGui::OpenPopup(POPUP);
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    SceneDocument &doc = *closing_.front();
    ImGui::Text("%s has unsaved changes.", doc.sceneName().c_str());
    ImGui::Spacing();
    enum class Answer { None, Save, Discard, Cancel } answer = Answer::None;
    if (ImGui::Button("Save") || ImGui::IsKeyPressed(ImGuiKey_Enter))
        answer = Answer::Save;
    ImGui::SameLine();
    if (ImGui::Button("Don't save"))
        answer = Answer::Discard;
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        answer = Answer::Cancel;

    if (answer == Answer::Cancel)
    {
        closing_.clear();
        quitAfterClosing_ = false;
        ImGui::CloseCurrentPopup();
    }
    else if (answer != Answer::None)
    {
        if (answer == Answer::Save)
        {
            saveScene(doc);
            if (doc.isDirty()) // the save failed: stop and let the message be read
            {
                closing_.clear();
                quitAfterClosing_ = false;
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
                return;
            }
        }
        closing_.pop_front();
        if (!quitAfterClosing_)
            closeScene(doc);
        if (closing_.empty())
        {
            ImGui::CloseCurrentPopup();
            if (quitAfterClosing_)
                running_ = false;
        }
    }
    ImGui::EndPopup();
}

void EditorApp::updateWindowTitle()
{
    std::string title = "duality editor";
    if (project_.isOpen())
        title = project_.settings().title + " - " + title;
    if (SceneDocument *doc = scenes_.active())
        title = doc->sceneName() + (doc->isDirty() ? "*" : "") + " - " + title;
    if (title != title_)
    {
        SDL_SetWindowTitle(window_, title.c_str());
        title_ = title;
    }
}

#include "editor/app/editor_app.h"
#include "editor/project/strings/key_rename.h"
#include "editor/project/builds/toolchain_here.h"
#include "editor/document/scene_queries/instance_insides.h"
#include "editor/document/scene_queries/kept_scene_files.h"
#include "editor/widgets/editor_checkbox.h"

#include "duality/asset_pipeline/navigation/navigation_baker.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/sound/chip_sound_presets.h"
#include "duality/core/math/geometry/collision_mesh.h"
#include "duality/platform/pc/crash_report/crash_handler.h"
#include "duality/nodes/3d/navigation/navigation_region3d.h"
#include "duality/render/3d/mesh.h"
#include "duality/render/textures/texture.h"
#include "editor/app/editor_executable.h"
#include "editor/app/editor_version.h"
#include "editor/app/side_by_side.h"
#include "editor/app/window_frame.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/tree_edits/add_node_command.h"
#include "editor/document/tree_edits/add_root_node_command.h"
#include "editor/document/tree_edits/branch_scene.h"
#include "editor/document/tree_edits/delete_node_command.h"
#include "editor/document/tree_edits/duplicate_node_command.h"
#include "editor/document/tree_edits/make_scene_root_command.h"
#include "editor/document/tree_edits/move_node_command.h"
#include "editor/document/tree_edits/node_clipboard.h"
#include "editor/document/tree_edits/reparent_to_new_node_command.h"
#include "editor/document/value_edits/set_canvas_flag_command.h"
#include "editor/document/value_edits/set_node_type_command.h"
#include "editor/document/value_edits/set_scene_file_command.h"
#include "editor/document/value_edits/set_scene_settings_command.h"
#include "editor/project/game_folder/file_import.h"
#include "editor/project/game_folder/file_operations.h"
#include "editor/project/game_folder/recycle_bin.h"
#include "editor/project/node_types/scene_warnings.h"
#include "editor/project/node_types/script_template.h"
#include "editor/project/project_list/new_game.h"
#include "editor/widgets/asset_load_notice.h"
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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <utility>

namespace {

constexpr int WIDTH = 1440, HEIGHT = 900; // logical pixels, before the display's scale

} // namespace

// --- Life cycle ----------------------------------------------------------------------------------

int EditorApp::run(const std::string &projectFolder, bool crashTest)
{
    crashTest_ = crashTest;
    if (!init())
        return 1;
    registerCommands();
    if (!projectFolder.empty())
        openProject(projectFolder);
    else if (!settings_.startInProjectList() && !settings_.lastProject().empty())
        openProject(settings_.lastProject());
    if (!project_.isOpen())
        refreshProjectList(true);

    // Idle: after a while with no input and nothing moving on its own (movingOnItsOwn), the loop waits
    // for an event instead of drawing at the display's rate, waking a few times a second for what is
    // polled (the project watcher, dialogs' answers, the DSi's messages).
    constexpr uint64_t QUIET_BEFORE_IDLE_MS = 750; // ImGui's tooltip and hover delays end well within it
    uint64_t lastInput = SDL_GetTicks();
    while (running_)
    {
        SDL_Event event;
        auto handle = [&] {
            ImGui_ImplSDL3_ProcessEvent(&event);
            dropEvent(event);
            if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                                 event.window.windowID == SDL_GetWindowID(window_)))
                requestQuit();
            lastInput = SDL_GetTicks();
        };
        if (SDL_GetTicks() - lastInput > QUIET_BEFORE_IDLE_MS && !movingOnItsOwn())
        {
            if (SDL_WaitEventTimeout(&event, dsiWatch_.watching() ? 100 : 250))
                handle();
        }
        while (SDL_PollEvent(&event))
            handle();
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
    finishTypeBuild();
    shutdown();
    return 0;
}

// What changes on screen without input, frame by frame: while any of it goes on, the loop draws at
// the display's rate. Anything slower (a file scan, a debounce, a status message's few seconds)
// is fine at the idle loop's few frames a second.
bool EditorApp::movingOnItsOwn() const
{
    const ImGuiIO &io = ImGui::GetIO();
    return runner_.state() != GameRunner::State::Idle || // a build's output, the running game's Remote tree
           registry_.running() || toolchainInstall_.running() ||
           animationPreview_.active() || particlesPreview_.active() || // playing in the canvas
           (modelPreview_ && modelPreview_->shown()) || inspectorAnimating_ || assetAudio_.playing() ||
           canvas_.dragging() || ImGui::IsAnyMouseDown() || ImGui::IsAnyItemActive() ||
           io.WantTextInput || storyPanel_.textFocused(); // a text cursor blinks
}

// Quitting while the game's type build runs: the window stays up, saying so, until it ends.
// Not stopped: a compile cut off partway can leave a truncated object file with a new date,
// which make then trusts until `build clean`. Closing again quits at once; the build goes on
// in its own process.
void EditorApp::finishTypeBuild()
{
    const auto started = std::chrono::steady_clock::now();
    while (registry_.building())
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            {
                registry_.abandon();
                return;
            }
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::Begin("##finishing", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started);
        ImGui::Text("Finishing the game's type build (%d s)...", int(seconds.count()));
        if (const EngineCompileProgress engine = registry_.engineProgress(); engine.total() > 0)
            ImGui::Text("Compiling the engine: %s", engine.text().c_str());
        ImGui::TextDisabled("Close again to quit now; the build then finishes on its own.");
        ImGui::End();
        ImGui::Render();
        const ImVec4 bg = ImGui::ColorConvertU32ToFloat4(monitor_style::BG);
        SDL_SetRenderDrawColorFloat(renderer_, bg.x, bg.y, bg.z, 1.0f);
        SDL_RenderClear(renderer_);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
        SDL_RenderPresent(renderer_); // vsync paces the loop
    }
}

bool EditorApp::init()
{
    // The log file first, so it holds every line, SDL_Init's failure included. The editor lives in
    // the duality folder's build/editor/ (SDL_GetBasePath needs no SDL_Init); the logs go beside it.
    {
        const std::time_t now = std::time(nullptr);
        char started[32];
        std::strftime(started, sizeof started, "%Y-%m-%d %H:%M:%S", std::localtime(&now));
        log_.openFile((utf8Path(SDL_GetBasePath()) / ".." / "logs").lexically_normal(),
                      std::string("duality editor ") + EDITOR_VERSION + ", " + SDL_GetPlatform() + ", started " +
                          started);
        installCrashHandler(*std::localtime(&now));
    }
    if (crashTest_)
        crash_handler::crashTestNullWrite();
    scenes_.setNodeRefSource({[this](const std::string &type, const std::string &property) {
                                  return assets_.catalog().isNodeRef(type, property);
                              },
                              [this](const std::string &name) { return sceneText(name); }});
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        log_.error(std::string("SDL_Init failed: ") + SDL_GetError());
        return false;
    }
    settings_.load();
    // The preview's navigation regions are baked here, from the preview's own bodies (no bake is compiled in).
    NavigationRegion3D::bakeMissing = bakeLive;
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

    // The engine for the canvas's preview, with the engine's own files (fonts/).
    engineFolder_ = editorEngineFolder();
    // For games made by New game: their build.cmd / run.cmd find the engine through this record.
    if (const std::string problem = writeEngineFolderRecord(settings_.folder(), engineFolder_); !problem.empty())
        log_.warning("The engine's folder isn't recorded for new games' build.cmd: " + problem);
    fillDefaultEmulatorPaths(); // needs the engine folder: the defaults sit beside it
    registerViewTemplateCommands();
    findToolchain();
    preview_ = std::make_unique<PreviewScene>();
    alongside_ = std::make_unique<PreviewScene>();
    // A model selected in the FileSystem panel: its scene on the sub engine, beside the canvas's.
    modelPreview_ = std::make_unique<ModelPreview>(
        [this](PreviewScene &scene, const std::string &name, std::vector<std::string> &problems) {
            const std::optional<std::string> text = sceneText(name);
            if (!text)
            {
                problems.push_back("no scene \"" + name + "\" (the model didn't convert)");
                return;
            }
            auto sources = [this](const std::string &n) { return sceneText(n); };
            std::vector<std::string> names = project_.sceneNames();
            for (const std::string &m : assets_.convertedSceneNames())
                names.push_back(m);
            scene.rebuild(name, *text, assets_, names, sources, problems, Engine::Sub);
        });
    assetInspector_.setModelPreview(modelPreview_.get());
    inspector_.animationPreview = &animationPreview_;
    inspector_.particlesPreview = &particlesPreview_;
    inspector_.soundPreview = &soundPreview_;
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
    style.TooltipPadding = editor_metrics::tooltipPadding();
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
    storyPanel_.close(); // saves the story's unsaved text
    saveStrings();
    assetLoader_.stop(); // waits for the file it is converting, if any
    // The preview's nodes use the assets' textures and maps: they go first.
    preview_.reset();
    alongside_.reset();
    modelPreview_.reset();
    assets_.clear();
    canvasTextures_.reset();
    projectList_.releaseTextures();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
}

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
        if (!project_.isOpen())
        {
            projectList_.setProblem(error);
            refreshProjectList(false); // the list shows it greyed
        }
        return;
    }
    while (scenes_.count() > 0)
        closeScene(scenes_.at(0));
    assetLoader_.cancel(); // another game's assets: this one starts from none (the notice)
    unloadPreviews();
    canvasTextures_->clear();
    assets_.clear();
    project_ = project;
    applyProjectLimits();
    settings_.projectOpened(project_.folder(), int64_t(std::time(nullptr)));
    settings_.save();
    log_.info("Opened " + project_.settings().title + " (" + project_.folder() + ")");
    loadAssets();
    loadStrings();
    registry_.watch(project_.folder(), engineFolder_, editorBuiltAt());
    watcher_.watch(project_.folder());
    if (!project_.settings().startScene.empty())
        openScene(project_.settings().startScene);
    else if (project_.sceneNames().empty())
        newScene(); // a new game: its first scene starts as an empty tab
}

// --- The project list ----------------------------------------------------------------------------

void EditorApp::requestProjectList()
{
    if (!closing_.empty())
        return; // already asking
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).isDirty())
            closing_.push_back(&scenes_.at(i));
    if (closing_.empty())
        closeProject();
    else
        listAfterClosing_ = true;
}

void EditorApp::closeProject()
{
    animationPanel_.saveAll(log_); // animation files aren't asked about: they are saved
    animationPanel_.projectClosed();
    while (scenes_.count() > 0)
        closeScene(scenes_.at(0));
    assetLoader_.cancel(); // its worker ends at its next file; nothing is handed over
    unloadPreviews();
    canvasTextures_->clear();
    assets_.clear();
    keyframes_.clear();
    registry_.watch("", engineFolder_);
    watcher_.watch("");
    storyPanel_.close();
    saveStrings();
    strings_.close();
    stringsErrors_.clear();
    storyCompiler_.follow("", "", "");
    inspectFile_ = false;
    project_ = EditorProject();
    refreshProjectList(true);
}

void EditorApp::refreshProjectList(bool scan)
{
    if (scan && !settings_.scanFolders().empty())
        projectScan_.start(settings_.scanFolders()); // its games join the list when it ends (drawProjectList)
    std::vector<ProjectListRow> rows;
    for (const KnownProject &k : settings_.projects())
        rows.push_back(readProjectListRow(k));
    projectList_.setRows(std::move(rows));
}

void EditorApp::drawProjectList()
{
    if (std::optional<std::vector<std::string>> found = projectScan_.poll())
    {
        if (addScannedProjects(settings_.projects(), *found, settings_.removedProjects()))
            settings_.save();
        refreshProjectList(false);
    }
    if (std::optional<ProjectListAction> action =
            projectList_.draw(renderer_, engineFolder_ + "/tools/icon.bmp", projectListTags(settings_.projects()),
                              !settings_.scanFolders().empty(), projectScan_.running()))
        projectListAction(*action);
}

void EditorApp::projectListAction(const ProjectListAction &action)
{
    using Kind = ProjectListAction::Kind;
    const auto known = [&]() -> KnownProject * {
        for (KnownProject &k : settings_.projects())
            if (k.folder == action.folder)
                return &k;
        return nullptr;
    };
    projectList_.setProblem("");
    switch (action.kind)
    {
    case Kind::Open:
        openProject(action.folder);
        return;
    case Kind::OpenOther:
        chooseProjectFolder();
        return;
    case Kind::ShowInExplorer:
        openExternally(action.folder);
        return;
    case Kind::ScanFolders:
        editorSettings_.open(settings_, EditorSettingsWindow::Tab::ProjectList);
        return;
    case Kind::NewGame:
    {
        // The folder offered: the first scan folder (games there show in the list), else the folder
        // holding the game opened last.
        std::string parent;
        if (!settings_.scanFolders().empty())
            parent = settings_.scanFolders().front();
        else if (const std::string last = settings_.lastProject(); !last.empty())
            parent = normalProjectFolder(utf8Text(utf8Path(last).parent_path()));
        projectList_.openNewGame(parent);
        return;
    }
    case Kind::Create:
    {
        std::string folder;
        if (const std::string problem = createGame(action.folder, action.text, engineFolder_, action.agentNotes, folder);
            !problem.empty())
            projectList_.newGameFailed(problem);
        else
            openProject(folder);
        return;
    }
    case Kind::Rename:
        projectList_.setProblem(renameProjectTitle(action.folder, action.text));
        break;
    case Kind::Duplicate:
    {
        std::string copy;
        const std::string problem = duplicateProject(action.folder, copy);
        projectList_.setProblem(problem);
        if (problem.empty())
        {
            KnownProject k{copy, 0, false, known() ? known()->tags : std::vector<std::string>{}};
            settings_.projects().push_back(k);
        }
        break;
    }
    case Kind::Remove:
        settings_.removeProject(action.folder);
        break;
    case Kind::RemoveMissing:
        for (const ProjectListRow &r : projectList_.rows())
            if (r.missing)
                settings_.removeProject(r.known.folder);
        break;
    case Kind::ToggleFavourite:
        if (KnownProject *k = known())
            k->favourite = !k->favourite;
        break;
    case Kind::SetTags:
        if (KnownProject *k = known())
            k->tags = parseProjectTags(action.text);
        break;
    case Kind::Rescan:
        settings_.clearRemovedProjects();
        settings_.save();
        refreshProjectList(true);
        return;
    }
    settings_.save();
    refreshProjectList(false);
}

void EditorApp::unloadPreviews()
{
    if (canvas_.dragging())
        canvas_.cancelDrag(*preview_);
    preview_->unload();
    alongside_->unload();
    modelPreview_->unload();
    previewDoc_ = nullptr;
}

// Converting can take tens of seconds (a game never built in its folder has no 3D texture cache), so
// a worker does it (assetLoader_) and swapAssets registers the result. Until then the panels work
// with the assets there are; a game's first load reads its types now, so the tree and the
// Inspector know them while the art converts.
void EditorApp::loadAssets()
{
    typesReadAtLoadStart_ = !assets_.hasAssets();
    if (typesReadAtLoadStart_)
        reloadTypes();
    if (!assetLoader_.busy())
        assetLoadStartedAt_ = SDL_GetTicks();
    assetLoader_.start({project_.folder(), engineFolder_});
}

void EditorApp::swapAssets(ConvertedAssets converted)
{
    ++typesVersion_; // the warnings follow the new types and assets
    unloadPreviews(); // their nodes use the old assets
    canvasTextures_->clear();
    std::vector<std::string> messages;
    if (!typesReadAtLoadStart_)
        assets_.loadTypes(project_.folder(), engineFolder_, messages);
    assets_.adopt(std::move(converted), messages);
    animationPreview_.stop();
    particlesPreview_.stop();
    inspector_.soundsFolder = project_.folder() + "/sounds";
    keyframes_.loadFolder(project_.folder() + "/animations", messages);
    for (const std::string &m : messages)
        log_.warning(m);
    refreshChoices();
    const double seconds = double(SDL_GetTicks() - assetLoadStartedAt_) / 1000;
    if (seconds >= 2) // the usual reload takes under a second: not worth a line
    {
        char line[64];
        std::snprintf(line, sizeof line, "Converted the game's assets in %.1f s", seconds);
        log_.info(line);
    }
}

bool EditorApp::previewMaterial(const ConvertedMaterial &material)
{
    if (assetLoader_.busy())
        return false; // about to be replaced by assets read before this edit
    unloadPreviews(); // their nodes hold the old one's texture; syncPreview builds the scene again
    return assets_.replaceMaterial(material);
}

void EditorApp::reloadTypes()
{
    ++typesVersion_; // the warnings follow the new types
    unloadPreviews(); // game types convert to their engine bases by the table being replaced
    std::vector<std::string> messages;
    assets_.loadTypes(project_.folder(), engineFolder_, messages);
    if (assets_.hasAssets()) // else the assets' load does it
    {
        assets_.addPlaceholders(messages);
        refreshChoices(); // the Inspector lists the new textures
    }
    for (const std::string &m : messages)
        log_.warning(m);
}

void EditorApp::pollRegistry()
{
    const auto gameRuns = [this] {
        return runner_.state() == GameRunner::State::Running && runner_.target() == PlayTarget::PcHost;
    };
    registry_.setBuildsGame(gameRuns() && settings_.playOptions().restartOnSave && toolchain_.chosen());
    std::string output;
    switch (registry_.poll(output))
    {
    case RegistryRefresh::Event::None:
        break;
    case RegistryRefresh::Event::Started:
        log_.info(std::string(registry_.startedForEngine() ? "The engine is newer than the game's list of types"
                                                           : "Source changed") +
                  (registry_.builtGame() ? ": rebuilding the running game (" : ": updating the game's types (") +
                  registry_.command() + ")");
        break;
    case RegistryRefresh::Event::Succeeded:
        problemsPanel_.set("Types", parseBuildProblems(output));
        reloadTypes();
        log_.info("Game types updated");
        // Not when it was stopped meanwhile, or Play was pressed (that build comes next).
        if (registry_.builtGame() && gameRuns() && !pendingPlay_)
            restartGame();
        break;
    case RegistryRefresh::Event::Failed:
    {
        // The compiler's messages, one per line; errors first in the log's colours.
        log_.error((registry_.builtGame() ? "The game couldn't be rebuilt, so it keeps running as it was: "
                                          : "The game's types couldn't be updated: ") +
                   registry_.command() + " failed");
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
    const EngineCompileProgress engine = registry_.engineProgress();
    inspector_.engineProgress = engine.text();
    if (engine.total() > 0 && !engineCompileSaid_)
        log_.info("Compiling the engine for this game: " + std::to_string(engine.total()) +
                  " files. The first build after an install or an update can take several minutes, and a change "
                  "to the engine limits compiles the part that uses them; later builds reuse the result.");
    engineCompileSaid_ = engine.total() > 0;
}

std::optional<std::string> EditorApp::sceneText(const std::string &name)
{
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).sceneName() == name)
            return scenes_.at(i).text();
    // The panels ask for instanced scenes every frame: the file is read again only when its time
    // changed (one stat, about a tenth of reading it).
    const std::string path = project_.scenePath(name);
    std::error_code error;
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(utf8Path(path), error);
    if (!error)
    {
        auto kept = diskSceneTexts_.find(path);
        if (kept != diskSceneTexts_.end() && kept->second.time == time)
            return kept->second.text;
        std::ifstream in(utf8Path(path), std::ios::binary);
        if (in)
        {
            std::stringstream text;
            text << in.rdbuf();
            diskSceneTexts_[path] = {time, text.str()};
            return text.str();
        }
    }
    return assets_.convertedScene(name);
}

void EditorApp::applyProjectLimits()
{
    preview_->setTreeMemory(size_t(projectLimit(project_.settings(), "sceneMemory")),
                            size_t(projectLimit(project_.settings(), "frameMemory")));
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
    c.stories = project_.storyNames();
    for (const std::string &m : assets_.convertedSceneNames())
        c.scenes.push_back(m);
    c.tileMaps = assets_.mapLayerNames();
    for (int i = 0; i < Mesh::count(); i++)
        c.meshes.push_back(Mesh::at(i).name);
    for (int i = 0; i < CollisionMesh::count(); i++)
        c.collisionMeshes.push_back(CollisionMesh::at(i).name);
    std::sort(c.collisionMeshes.begin(), c.collisionMeshes.end());
    c.materials = assets_.materialNames();
    std::sort(c.materials.begin(), c.materials.end());
    c.layerNames = project_.settings().collisionLayers;
    c.meshLayerNames = project_.settings().meshLayers;
    // The project's screen plan's layers (a scene with its own plan has its own: the inspector).
    const ScreenPlanSpec plan = project_.settings().hasScreenPlan ? project_.settings().screenPlan : ScreenPlanSpec{};
    for (int bg = 0; bg < BG_COUNT; bg++)
        if (!plan.names[bg].empty())
            c.screenLayers.push_back(plan.names[bg]);
    c.stringKeys = std::move(inspectorChoices_.stringKeys); // syncPreviewLanguage's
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
    if (saveAsDoc_ == &doc)
        saveAsDoc_ = nullptr;
    scenes_.close(doc);
}

// The preview shows the active scene as it is now: rebuilt when another scene becomes
// active or the scene changes (each command, undo, redo).
void EditorApp::syncPreview()
{
    if (assetLoader_.busy())
        return; // the assets are converting: swapAssets rebuilds the preview, with every edit made meanwhile
    SceneDocument *doc = scenes_.active();
    if (doc == previewDoc_ && (!doc || doc->revision() == previewRevision_))
        return;
    if (canvas_.dragging())
        canvas_.cancelDrag(*preview_);
    previewDoc_ = doc;
    if (!doc || doc->nodeCount() == 0) // an empty scene shows nothing until it has a root
    {
        preview_->unload();
        previewProblems_.clear();
        return;
    }
    previewRevision_ = doc->revision();
    animationPreview_.sceneRebuilt();
    particlesPreview_.sceneRebuilt();

    auto sources = [this](const std::string &name) { return sceneText(name); };
    std::vector<std::string> names = project_.sceneNames();
    for (const std::string &m : assets_.convertedSceneNames())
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
    // (Each scene's file is kept read: keptSceneFile, and sceneText's copies of the files.)
    for (const std::string &name : project_.sceneNames())
        if (std::optional<std::string> text = sceneText(name))
        {
            const std::shared_ptr<const SceneFile> file = keptSceneFile(name, *text);
            if (file && SetSceneSettingsCommand::read(*file).layout == SceneLayout::Single)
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
    const std::vector<std::string> maps = assets_.convertedSceneNames();
    if (std::find(scenes.begin(), scenes.end(), name) != scenes.end() ||
        std::find(maps.begin(), maps.end(), name) != maps.end())
        return "there is a scene called '" + name + "'";
    return "";
}

// --- Scenes without a file ----------------------------------------------------------------------

void EditorApp::newScene()
{
    focusScene_ = &scenes_.openUntitled();
}

std::string EditorApp::tabTitle(const SceneDocument &doc) const
{
    // The id after ### keeps the window (its dock place) while the name changes. An untitled
    // scene's is its address; after Save as the scene's path takes over (a new window, focused).
    const std::string id = doc.untitled() ? "untitled " + std::to_string(uintptr_t(&doc)) : doc.path();
    return doc.tabName() + "###" + id;
}

void EditorApp::requestSaveAs(SceneDocument &doc, AfterSaveAs after)
{
    if (doc.nodeCount() == 0)
    {
        log_.info("An empty scene: choose its root in the Scene panel before saving it");
        return;
    }
    saveAsDoc_ = &doc;
    afterSaveAs_ = after;
    saveAsOpening_ = true;
    // The root's name as a file name, Godot's way: Node2D -> node2d, PlayerShip -> player_ship.
    saveAsName_.clear();
    const std::string root = doc.nodeName(0);
    for (size_t i = 0; i < root.size(); i++)
    {
        const unsigned char ch = static_cast<unsigned char>(root[i]);
        if (std::isupper(ch) && i > 0 && std::islower(static_cast<unsigned char>(root[i - 1])))
            saveAsName_ += '_';
        if (std::isalnum(ch) || ch == '_')
            saveAsName_ += char(std::tolower(ch));
    }
}

bool EditorApp::saveUntitled(SceneDocument &doc, const std::string &name)
{
    std::error_code ec;
    std::filesystem::create_directories(utf8Path(project_.folder() + "/scenes"), ec);
    std::string error;
    if (!doc.saveAs(project_.scenePath(name), error))
    {
        log_.error(error);
        return false;
    }
    log_.info("Saved " + doc.path());
    watcher_.markSeen({doc.path()}); // rescanned here: the watcher needn't report it
    project_.rescan();
    refreshChoices();
    focusScene_ = &doc; // its window changed (tabTitle)
    return true;
}

void EditorApp::drawSaveAsDialog()
{
    const char *POPUP = "Save scene as";
    if (saveAsOpening_)
    {
        ImGui::OpenPopup(POPUP);
        saveAsOpening_ = false;
    }
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (!saveAsDoc_)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::TextUnformatted("The scene's name:");
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
    const bool enter =
        textInput("##scene", saveAsName_, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    const std::string problem = newSceneProblem(saveAsName_);
    ImGui::TextDisabled("scenes/%s.scene.json", saveAsName_.c_str());
    if (!problem.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", problem.c_str());
    ImGui::BeginDisabled(!problem.empty());
    bool done = false;
    if ((ImGui::Button("Save") || enter) && problem.empty())
    {
        done = true;
        SceneDocument &doc = *std::exchange(saveAsDoc_, nullptr);
        if (saveUntitled(doc, saveAsName_) && afterSaveAs_ != AfterSaveAs::Nothing)
            play(afterSaveAs_ == AfterSaveAs::PlayThisScene);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || done)
    {
        saveAsDoc_ = nullptr;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorApp::drawStartSceneQuestion()
{
    const char *POPUP = "No start scene";
    if (std::exchange(startSceneAsked_, false))
        ImGui::OpenPopup(POPUP);
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::Text("The game has no start scene. Start it in %s?", startSceneOffer_.c_str());
    ImGui::TextDisabled("Project Settings can change it later.");
    ImGui::Spacing();
    const std::string use = "Use " + startSceneOffer_;
    bool close = false;
    if (ImGui::Button(use.c_str()) || ImGui::IsKeyPressed(ImGuiKey_Enter))
    {
        close = true;
        std::string error;
        if (project_.setStartScene(startSceneOffer_, error))
        {
            log_.info("The start scene is now " + startSceneOffer_ + " (project.json)");
            if (projectSettings_.isOpen())
                projectSettings_.open(project_.folder()); // its fields read the file again
            play(false);
        }
        else
            log_.error(error);
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape) || close)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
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
    drawSaveAsDialog();
    drawStartSceneQuestion();
    SceneDocument *doc = scenes_.active();
    if (std::optional<AddNodeChoice> choice = addDialog_.draw(assets_.catalog()))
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
        else if (choice->root)
        {
            if (doc && doc->nodeCount() == 0)
                doc->execute(std::make_unique<AddRootNodeCommand>(choice->type));
        }
        else if (doc && doc->nodeCount() > 0)
            // Under the selection (a node inside an instance: there, Godot's editable children),
            // named after its type.
            doc->execute(std::make_unique<AddNodeCommand>(
                std::max(doc->selected, 0), OrderedJson{{"name", choice->type}, {"type", choice->type}},
                doc->selectedInner, insideNamesAt(*doc, std::max(doc->selected, 0), doc->selectedInner)));
    }
    if (std::optional<AttachScriptChoice> choice =
            attachDialog_.draw([this](const AttachScriptChoice &c) { return attachProblem(c); }))
        attachScript(*choice);
    const std::string open = doc ? doc->sceneName() : "";
    if (std::optional<std::string> scene = instanceDialog_.draw(project_.sceneNames(), assets_.convertedSceneNames(), open))
        if (doc && doc->nodeCount() > 0)
            doc->execute(std::make_unique<AddNodeCommand>(
                std::max(doc->selected, 0), OrderedJson{{"name", assetNodeName(*scene)}, {"instance", *scene}},
                doc->selectedInner, insideNamesAt(*doc, std::max(doc->selected, 0), doc->selectedInner)));
}

std::vector<std::string> EditorApp::insideNamesAt(const SceneDocument &doc, int node, const std::string &inner)
{
    const OrderedJson &entry = doc.node(node);
    if (!entry.contains("instance") || !entry["instance"].is_string())
        return {};
    const SceneTextSource sources = [this](const std::string &name) { return sceneText(name); };
    return insideChildNames(instanceInsides(entry["instance"].get<std::string>(), sources), inner);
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
    case Kind::OpenStory: openStory(action.name); break;
    case Kind::OpenStrings: openStrings(); break;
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
    case Kind::NewMaterial:
    {
        // Plain white and lit, every key at its default (the Inspector's material editor makes the rest).
        const std::string relative = action.path + "/" + action.name + ".material.json";
        const std::filesystem::path file = utf8Path(projectPath(relative));
        std::error_code ec;
        if (std::filesystem::exists(file, ec))
        {
            log_.warning("New material: " + relative + " exists already.");
            break;
        }
        std::filesystem::create_directories(file.parent_path(), ec);
        std::ofstream out(file, std::ios::binary);
        out << "{\n}\n";
        out.close();
        if (!out)
            log_.warning("New material: can't write " + relative);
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
    // Renaming only the case (Robot.png -> robot.png) or to the same place: nothing to do.
    std::string error;
    const size_t slash = to.rfind('/');
    const std::string toName = to.substr(slash == std::string::npos ? 0 : slash + 1);
    const std::string toFolder = slash == std::string::npos ? "" : to.substr(0, slash);
    // An asset that would lose the name scenes give it stays where it is (art out of art/).
    const std::vector<std::string> losing = assetsLosingNames(project_.folder(), from, to);
    if (!losing.empty())
    {
        log_.warning("Not " + std::string(rename ? "renamed: " : "moved: ") + losing.front() +
                     (losing.size() > 1 ? " and " + std::to_string(losing.size() - 1) + " more" : "") +
                     " would no longer be an asset scenes can name (each kind stays in its own folder: "
                     "art/, sounds/, models/, materials/, maps/, fonts/; scenes directly in scenes/)");
        return;
    }
    // Open scenes whose own file moves: their tabs follow it.
    std::vector<SceneDocument *> movingTabs;
    const std::string wholeFrom = projectPath(from);
    for (int i = 0; i < scenes_.count(); i++)
    {
        const std::string &p = scenes_.at(i).path();
        if (p == wholeFrom || p.rfind(wholeFrom + "/", 0) == 0)
            movingTabs.push_back(&scenes_.at(i));
    }
    const std::string done = rename ? renameProjectEntry(project_.folder(), from, toName, error)
                                    : moveProjectEntry(project_.folder(), from, toFolder, error);
    if (done.empty())
    {
        log_.warning(from + ": " + error);
        return;
    }
    log_.info((rename ? "Renamed " : "Moved ") + from + " to " + done);
    const std::string wholeDone = projectPath(done);
    std::vector<std::string> seen;
    for (SceneDocument *doc : movingTabs)
    {
        seen.push_back(doc->path());
        doc->fileMoved(wholeDone + doc->path().substr(wholeFrom.size()));
        seen.push_back(doc->path());
    }
    watcher_.markSeen(seen);
    std::vector<std::string> notes;
    for (const auto &[a, b] : moveCompanions(project_.folder(), from, done, notes))
        log_.info("Moved " + a + " to " + b + " with it");
    for (const std::string &note : notes)
        log_.warning(note);
    // What names its assets follows (Godot does the same).
    const std::vector<AssetRename> renames = assetRenames(project_.folder(), from, done);
    if (!renames.empty())
    {
        AssetProperties properties;
        for (const CatalogType &t : assets_.catalog().types())
            for (const CatalogMember &m : t.properties)
                if (m.type == "Texture" || m.type == "Sound" || m.type == "Font" || m.type == "Scene" ||
                    m.type == "TileMap" || m.type == "Mesh" || m.type == "Material" || m.type == "CollisionMesh")
                    properties[m.type].insert(m.name);
        const std::string what = renames.front().from + (renames.size() > 1 ? " ..." : "");
        // Open scenes take it in memory, as an edit to undo; their files are left alone.
        std::set<std::string> open;
        std::filesystem::path base = utf8Path(project_.folder()).lexically_normal();
        if (!base.has_filename()) // "C:/games/robot/"
            base = base.parent_path();
        for (int i = 0; i < scenes_.count(); i++)
        {
            SceneDocument &doc = scenes_.at(i);
            if (!doc.untitled())
            {
                const std::u8string inProject =
                    utf8Path(doc.path()).lexically_normal().lexically_relative(base).generic_u8string();
                open.insert(std::string(inProject.begin(), inProject.end())); // "scenes/level1.scene.json"
            }
            SceneFile file = doc.file();
            if (renameInSceneFile(file, renames, properties))
            {
                doc.execute(std::make_unique<SetSceneFileCommand>(std::move(file), "Rename " + what));
                log_.info("Updated " + doc.tabName() + " (open: save it to keep the change)");
            }
        }
        for (const std::string &scene : renameInScenes(project_.folder(), renames, properties, open))
            log_.info("Updated " + scene + " (it named " + what + ")");
        for (const std::string &file : renameInAssetFiles(project_.folder(), renames))
            log_.info("Updated " + file + " (it named " + what + ")");
        for (const std::string &quote : sourcesQuoting(project_.folder(), renames))
            log_.warning(quote + ": game code isn't changed, update it by hand");
        if (std::any_of(renames.begin(), renames.end(), [](const AssetRename &r) {
                return r.kind == ProjectFileKind::Scene || r.kind == ProjectFileKind::Map || r.kind == ProjectFileKind::Model;
            }))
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
        // Windows' message for a file no program is set to open reads "The operation completed
        // successfully": say what it means instead.
        log_.error(path + ": can't open it: no program is set to open this kind of file, or it didn't start (" +
                   SDL_GetError() + ")");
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

void EditorApp::chooseProjectFolder()
{
    auto answer = [](void *self, const char *const *files, int) {
        auto *app = static_cast<EditorApp *>(self);
        std::lock_guard<std::mutex> lock(app->dialogMutex_);
        if (files && files[0])
            app->chosenFolder_ = files[0];
    };
    // In the folder holding the game opened last, so it and its siblings are a click away
    // (Windows' dialog wants '\' separators there).
    std::string start;
    std::error_code ec;
    if (const std::string last = settings_.lastProject(); !last.empty())
        if (std::filesystem::path parent = utf8Path(last).parent_path(); std::filesystem::is_directory(parent, ec))
            start = utf8Text(parent.make_preferred());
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
        if (toolchainReady())
            runner_.play(request);
    }
}

// --- Play ----------------------------------------------------------------------------------------

namespace {

// Where an emulator is when the settings don't say: on Linux and macOS first where its packages put
// it (the app bundle, or a program on PATH); else beside the duality folder, as tools/run.cmd expects.
// `name`: the app bundle's and the Windows program's name; `program`: the one on PATH.
std::string defaultEmulator(const std::string &engineFolder, const char *folder, const char *name,
                            const char *program)
{
#ifndef _WIN32
    std::vector<std::filesystem::path> candidates = {std::string("/Applications/") + name + ".app/Contents/MacOS/" + name};
    if (const char *pathVariable = std::getenv("PATH"))
    {
        std::string folders = pathVariable;
        for (size_t start = 0, end; start <= folders.size(); start = end + 1)
        {
            end = std::min(folders.find(':', start), folders.size());
            if (end > start)
                candidates.push_back(std::filesystem::path(folders.substr(start, end - start)) / program);
        }
    }
    for (const std::filesystem::path &candidate : candidates)
        if (std::error_code ignored; std::filesystem::is_regular_file(candidate, ignored))
            return candidate.string();
#else
    (void)program;
#endif
    std::string path = utf8Text(
        (utf8Path(engineFolder) / ".." / "emulators" / folder / (std::string(name) + ".exe")).lexically_normal());
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

} // namespace

void EditorApp::fillDefaultEmulatorPaths()
{
    if (!settings_.needsDefaultEmulatorPaths())
        return;
    std::vector<EmulatorEntry> emulators = settings_.emulators();
    for (EmulatorEntry &e : emulators)
        if (e.path.empty())
            e.path = e.name == "DeSmuME" ? defaultEmulator(engineFolder_, "desmume", "DeSmuME", "desmume")
                                         : defaultEmulator(engineFolder_, "melonDS", "melonDS", "melonDS");
    settings_.setEmulators(emulators);
    settings_.save();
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
    r.target = settings_.playTarget();
    r.dsiMac = settings_.dsiMac(project_.folder());
    r.projectFolder = project_.folder();
    r.engineFolder = engineFolder_;
    if (const ToolchainCandidate *c = toolchain_.chosen())
        r.buildEnvironment = toolchainEnvironment(c->paths, engineFolder_);
    r.romName = project_.settings().name;
    if (thisScene && scenes_.active())
        r.scene = scenes_.active()->sceneName();
    if (const EmulatorEntry *e = findEmulator(settings_.emulators(), settings_.playEmulator()))
        r.emulator = *e;
    const PlayOptions &o = settings_.playOptions();
    if (o.shapes)
        r.hostArgs.push_back("--shapes");
    if (o.paused)
        r.hostArgs.push_back("--paused");
    if (o.monitor)
        r.hostArgs.push_back("--monitor");
    if (o.muted)
        r.hostArgs.push_back("--mute");
    r.twoPlayers = o.twoPlayers;
    if (o.scale > 0)
        r.hostArgs.insert(r.hostArgs.end(), {"--scale", std::to_string(o.scale)});
    return r;
}

void EditorApp::findToolchain()
{
    toolchain_ = findToolchainHere(engineFolder_, settings_.toolchainPaths());
    const ToolchainCandidate *c = toolchain_.chosen();
    registry_.setBuildEnvironment(c ? toolchainEnvironment(c->paths, engineFolder_) : EnvironmentChanges{});
    if (!c && toolchain_.bundledInstallable && !toolchain_.bundledInstalled)
    {
        // A Linux or macOS full zip's first start: install its toolchain, then look again.
        if (!toolchainInstall_.running())
        {
            log_.info("Installing duality's toolchain from toolchain/packages into toolchain/wonderful "
                      "(about a minute, offline)");
            toolchainInstall_.install(engineFolder_);
        }
    }
    else if (!c)
        log_.error(noToolchainMessage(toolchain_));
    else if (const std::string warning = versionWarning(toolchain_); !warning.empty())
        log_.warning(warning);
}

bool EditorApp::toolchainReady()
{
    for (const std::string &problem : {folderSpaceProblem("duality", engineFolder_),
                                       folderSpaceProblem("The game", project_.folder())})
        if (!problem.empty())
            log_.warning(problem);
    // A refusal goes to the Output panel and into a dialog: the Output panel alone may be out of
    // sight, and Play then seems to do nothing.
    if (toolchainInstall_.running())
    {
        buildRefused_ = BuildRefusal::ToolchainBusy;
        log_.warning("duality's toolchain is being installed or removed; try again when it's done.");
        return false;
    }
    if (toolchain_.chosen())
        return true;
    buildRefused_ = BuildRefusal::NoToolchain;
    log_.error(noToolchainMessage(toolchain_));
    return false;
}

void EditorApp::pollRemote()
{
    if (runner_.state() != GameRunner::State::Running || runner_.target() != PlayTarget::PcHost)
    {
        treePanel_.remote = nullptr;
        if (remote_.hasTree() || remote_.selected() || remote_.place())
            remote_.clear(); // Play ended: so did the game's edits
        return;
    }
    treePanel_.remote = &remote_;
    for (const std::string &answer : runner_.takeRemoteAnswers())
        remote_.receive(answer);
    if (treePanel_.showingRemote()) // the game is asked only while someone looks
        for (const std::string &request : remote_.requests(SDL_GetTicks()))
            runner_.sendRemote(request);
}

void EditorApp::drawBuildRefusedDialog()
{
    if (buildRefused_ == BuildRefusal::None)
        return;
    const char *POPUP = "##buildRefused";
    if (!ImGui::IsPopupOpen(POPUP))
        ImGui::OpenPopup(POPUP);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, editor_metrics::dialogPadding());
    const bool shown = ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoTitleBar |
                                                                   ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    if (!shown)
        return;
    ImGui::PushTextWrapPos(editor_metrics::dialogTextWidth());
    const bool busy = buildRefused_ == BuildRefusal::ToolchainBusy;
    const bool bundledBroken = toolchain_.bundledInstallable && toolchain_.bundledInstalled;

    // The headline and what it means
    ImGui::PushFont(fonts_.sansBold);
    ImGui::TextUnformatted(busy ? "The toolchain is being installed" : "No DS toolchain found");
    ImGui::PopFont();
    ImGui::Dummy({0, editor_metrics::dialogParagraphGap()});
    if (busy)
        ImGui::TextUnformatted("duality's toolchain is being installed or removed. Try again when it's done; "
                               "the Output panel says when.");
    else
        ImGui::TextUnformatted("Games are built with BlocksDS and an ARM compiler for the DS. "
                               "None that works was found on this computer.");

    // Where the editor looked, and why each place didn't work
    if (!busy)
    {
        ImGui::Dummy({0, editor_metrics::dialogSectionGap()});
        ImGui::TextUnformatted("Places looked in:");
        for (const ToolchainCandidate &c : toolchain_.tried)
        {
            ImGui::Dummy({0, editor_metrics::inGroup()});
            ImGui::Bullet();
            ImGui::TextUnformatted(toolchainSourceName(c.source));
            ImGui::Indent(ImGui::GetTreeNodeToLabelSpacing());
            ImGui::TextDisabled("%s", c.problem.c_str());
            ImGui::Unindent(ImGui::GetTreeNodeToLabelSpacing());
        }

        // What to do
        ImGui::Dummy({0, editor_metrics::dialogSectionGap()});
        if (bundledBroken)
            ImGui::TextUnformatted("duality's own toolchain is installed but doesn't work: its install failed, or "
                                   "duality's folder moved. Edit > Reinstall toolchain installs it again.");
        else
            ImGui::TextUnformatted("Set the toolchain's folders in Editor settings, or use the release's full zip "
                                   "(its name ends in -full.zip), which comes with a toolchain.");
    }
    ImGui::PopTextWrapPos();

    // The buttons, on the right
    ImGui::Dummy({0, editor_metrics::dialogSectionGap()});
    const ImGuiStyle &style = ImGui::GetStyle();
    const char *SETTINGS = "Open Editor settings";
    const float buttonsWidth = (busy ? 0 : ImGui::CalcTextSize(SETTINGS).x + 2 * style.FramePadding.x +
                                               style.ItemSpacing.x) +
                               ImGui::CalcTextSize("Close").x + 2 * style.FramePadding.x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - buttonsWidth));
    bool close = false;
    if (!busy)
    {
        if (ImGui::Button(SETTINGS))
        {
            editorSettings_.open(settings_, EditorSettingsWindow::Tab::Paths);
            close = true;
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    if (close)
    {
        buildRefused_ = BuildRefusal::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorApp::pollToolchainInstall()
{
    std::string output;
    switch (toolchainInstall_.poll(output))
    {
    case ToolchainInstall::Event::None:
        return;
    case ToolchainInstall::Event::Installed:
        log_.info(output);
        break;
    case ToolchainInstall::Event::Removed:
        log_.info("Deleted duality's toolchain folder.");
        break;
    case ToolchainInstall::Event::Failed:
        log_.error("duality's toolchain couldn't be installed or removed:\n" + output);
        break;
    }
    findToolchain();
}

namespace {
constexpr const char *ISSUES_ADDRESS = "https://github.com/20akshay00/Duality/issues";
}

// The crash handler (docs/crash-reports-plan.md, R2), installed right after the log opens. Its report
// goes beside the logs, named for this session's start; the file is made only if a crash happens.
// Before that, the newest report of an earlier session is picked up, to be offered once.
void EditorApp::installCrashHandler(const std::tm &started)
{
    const std::string problem =
        crashReports_.open((utf8Path(SDL_GetBasePath()) / ".." / "crash-reports").lexically_normal());
    if (!problem.empty())
        log_.warning("crash reports: " + problem);
    else
        lastCrashReport_ = crashReports_.newestUnshown();
    crash_handler::Setup setup;
    setup.program = "duality editor";
    setup.version = EDITOR_VERSION;
    if (problem.empty())
        setup.reportPath = utf8Text(crashReports_.folder() / CrashReportFolder::reportName(started));
    setup.logPath = utf8Text(log_.filePath());
    crash_handler::install(setup);
    if (!lastCrashReport_.empty())
        log_.warning("The editor crashed in an earlier session; its report is " +
                     utf8Text(crashReports_.folder() / lastCrashReport_));
}

// Offered once, at the start after a crash. The handler itself shows nothing: at that point the
// program's state is unknown, and SDL may be what crashed.
void EditorApp::drawLastCrashDialog()
{
    if (lastCrashReport_.empty())
        return;
    const char *POPUP = "The editor crashed";
    if (!ImGui::IsPopupOpen(POPUP))
    {
        ImGui::OpenPopup(POPUP);
        crashReports_.markShown(lastCrashReport_);
    }
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::TextUnformatted("The editor crashed in an earlier session and saved a report:");
    ImGui::Text("%s", utf8Text(crashReports_.folder() / lastCrashReport_).c_str());
    ImGui::Spacing();
    ImGui::TextUnformatted("To help fix it, attach the report to a new issue at");
    ImGui::TextUnformatted(ISSUES_ADDRESS);
    ImGui::TextUnformatted("It holds file paths from this computer, which can include your user name.");
    ImGui::Spacing();
    bool close = false;
    if (ImGui::Button("Open folder"))
    {
        openExternally(utf8Text(crashReports_.folder()));
        close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy issues address"))
        ImGui::SetClipboardText(ISSUES_ADDRESS);
    ImGui::SameLine();
    if (ImGui::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    if (close)
    {
        lastCrashReport_.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

// Remove toolchain asks first: on Windows, and once toolchain/packages is gone, only the full zip
// brings it back.
void EditorApp::drawRemoveToolchainDialog()
{
    if (!removeToolchainAsked_)
        return;
    const char *POPUP = "Remove toolchain";
    if (!ImGui::IsPopupOpen(POPUP))
        ImGui::OpenPopup(POPUP);
    if (!ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::Text("Delete duality's toolchain folder (%s/toolchain)?", engineFolder_.c_str());
    ImGui::TextUnformatted("Only unzipping the release's full zip again brings it back. A toolchain you\n"
                           "installed yourself isn't touched.");
    ImGui::Spacing();
    bool close = false;
    if (ImGui::Button("Delete"))
    {
        toolchainInstall_.remove(engineFolder_);
        close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    if (close)
    {
        removeToolchainAsked_ = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void EditorApp::play(bool thisScene)
{
    if (!project_.isOpen() || !toolchainReady())
        return;
    // The build reads the scene files: what is open is saved first, as Godot does; an untitled
    // scene with a root asks its name first, and Play goes on once it has one.
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).untitled() && scenes_.at(i).nodeCount() > 0)
        {
            focusScene_ = &scenes_.at(i);
            requestSaveAs(scenes_.at(i), thisScene ? AfterSaveAs::PlayThisScene : AfterSaveAs::Play);
            return;
        }
    // No start scene: the game would start with empty screens (or the only scene). Offer the open one.
    SceneDocument *active = scenes_.active();
    if (!thisScene && project_.settings().startScene.empty() && active && !active->untitled())
    {
        startSceneOffer_ = active->sceneName();
        startSceneAsked_ = true;
        return;
    }
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).isDirty())
            saveScene(scenes_.at(i));
    saveStrings();
    const PlayRequest request = playRequest(thisScene);
    // Output to the front: the build's lines and Play's stages show there (a failed build later
    // brings Problems forward instead).
    ImGui::SetWindowFocus("Output");
    if (registry_.running())
    {
        pendingPlay_ = request;
        log_.info("Play: waiting for the game's types to update");
        return;
    }
    startPlay(request);
}

void EditorApp::startPlay(const PlayRequest &request)
{
    played_ = request;
    playedPlace_.clear();
    remote_.clear(); // a game still running ends here, with its nodes
    runner_.play(request);
}

void EditorApp::restartGame()
{
    // A second save can come before the restarted game has said where it is: it was sent there.
    if (remote_.place())
        playedPlace_ = remote_.place()->hostArguments(played_.twoPlayers);
    PlayRequest request = played_;
    request.alreadyBuilt = true;
    // "Start paused" is for the first look at a game, not for every save.
    std::erase(request.hostArgs, "--paused");
    request.hostArgs.insert(request.hostArgs.end(), playedPlace_.begin(), playedPlace_.end());
    remote_.clear(); // its nodes are the old process's
    log_.info("Play: restarting the game with the saved scripts");
    runner_.play(request);
}

// Play on the DSi asks which DSi (several answered) or its pairing code (never paired, or
// refused); the runner waits for the answer (docs/learning/remote-run.html, step R5).
void EditorApp::drawDsiQuestion()
{
    const std::optional<DsiQuestion> question = runner_.dsiQuestion();
    if (!question || question->choices.empty())
    {
        dsiQuestionShown_ = false;
        return;
    }
    const char *id = "Play on the DSi###dsiQuestion";
    if (!dsiQuestionShown_)
    {
        ImGui::OpenPopup(id);
        dsiQuestionShown_ = true;
        dsiChoice_ = 0;
        dsiCode_[0] = 0;
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {0.5f, 0.5f});
    bool open = true;
    if (ImGui::BeginPopupModal(id, &open, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (!question->why.empty())
            ImGui::TextColored(ImColor(monitor_style::ERR), "%s", question->why.c_str());
        const std::vector<dsi_link::FoundDsi> &choices = question->choices;
        dsiChoice_ = std::clamp(dsiChoice_, 0, int(choices.size()) - 1);
        if (choices.size() > 1)
        {
            ImGui::TextUnformatted("Several DSis answered. Send to:");
            for (int i = 0; i < int(choices.size()); i++)
            {
                const std::string label = choices[i].ownerName + "'s DSi (" + choices[i].address + ", " +
                                          choices[i].mac + ")##" + std::to_string(i);
                if (ImGui::RadioButton(label.c_str(), dsiChoice_ == i))
                    dsiChoice_ = i;
            }
        }
        else
            ImGui::Text("%s's DSi at %s", choices[0].ownerName.c_str(), choices[0].address.c_str());
        const dsi_link::FoundDsi &dsi = choices[dsiChoice_];
        const uint32_t saved = dsi_link::loadPairingCode(dsi.mac);
        const bool needCode = question->askCode || saved == 0;
        if (needCode)
        {
            ImGui::TextUnformatted("Type the pairing code dlreceive shows on the DSi (four digits).");
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(ImGui::CalcTextSize("00000").x + ImGui::GetStyle().FramePadding.x * 2);
            ImGui::InputText("##code", dsiCode_, 5, ImGuiInputTextFlags_CharsDecimal);
        }
        const uint32_t code = needCode ? uint32_t(std::atoi(dsiCode_)) : saved;
        const bool ready = code != 0 && (!needCode || std::strlen(dsiCode_) == 4);
        ImGui::BeginDisabled(!ready);
        if (ImGui::Button("Send") || (ready && ImGui::IsKeyPressed(ImGuiKey_Enter)))
        {
            runner_.answerDsi(dsi.mac, code);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            runner_.answerDsi("", 0);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!open)
        runner_.answerDsi("", 0);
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
        {
            applyProjectLimits();
            refreshChoices();
        }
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
    if (changes.strings)
    {
        std::ifstream in(utf8Path(projectPath("strings.csv")), std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        const bool ownSave = strings_.isOpen() && in && text.str() == stringTableCsv(strings_.table());
        if (!ownSave && strings_.isDirty())
            log_.warning("strings.csv changed outside the editor; the Strings panel keeps its unsaved changes "
                         "(saving writes over the outside change)");
        else if (!ownSave)
        {
            loadStrings();
            log_.info("Reloaded strings.csv (changed outside the editor)");
        }
    }
    if (changes.assets)
    {
        log_.info("Art, maps, fonts, sounds, models or materials changed: converting them again");
        loadAssets();
    }
}

void EditorApp::showDocs()
{
    if (const char *help = hoveredToolbarHelp())
    {
        docsPanel_.showToolbarHelp(help);
        return;
    }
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
    std::optional<std::vector<BuildProblem>> fromDsi = dsiWatch_.poll(log_);
    // Back in dlreceive (the game quit: Stop, the combo, the power button): Play is over.
    if (std::optional<std::string> program = dsiWatch_.takeProgramStarted();
        program && *program == dsi_link::RECEIVER_PROGRAM && runner_.dsiGameEnded())
        log_.info("Play: the game on the DSi ended (dlreceive is back)");
    if (fromDsi)
    {
        const bool panicked = !fromDsi->empty();
        problemsPanel_.set("DSi", std::move(*fromDsi));
        if (panicked)
            ImGui::SetWindowFocus(ProblemsPanel::WINDOW_ID);
    }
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
    // The DSi panel, beside Output, once there is a DSi to speak of.
    if (dsiWatch_.watching() || dsiWatch_.frames().count() > 0 || settings_.playTarget() == PlayTarget::DsiWifi)
    {
        if (const ImGuiWindow *output = ImGui::FindWindowByName("Output"); output && output->DockId)
            ImGui::SetNextWindowDockID(output->DockId, ImGuiCond_FirstUseEver);
        dsiPanel_.draw(dsiWatch_.frames(), dsiWatch_.watching(), dsiWatch_.receiverRunning());
    }
    drawDsiQuestion();
}

void EditorApp::openStory(const std::string &story)
{
    storyPanel_.open(project_.folder(), story);
    storyCompiler_.follow(engineFolder_, project_.folder(), story);
    ImGui::SetWindowFocus(StoryPanel::WINDOW_ID); // its tab to the front, if it was open already
}

void EditorApp::drawStory(ImGuiID centralNode)
{
    if (std::optional<StoryCompileResult> result = storyCompiler_.poll())
    {
        problemsPanel_.set("Story", result->problems);
        storyPanel_.compiled(*result);
        if (!result->ok)
        {
            log_.error("The story \"" + result->story + "\" doesn't compile:");
            size_t from = 0;
            while (from < result->output.size())
            {
                size_t end = result->output.find('\n', from);
                if (end == std::string::npos)
                    end = result->output.size();
                std::string line = result->output.substr(from, end - from);
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.rfind("ERROR", 0) == 0 || line.find("error:") != std::string::npos)
                    log_.error(line);
                else if (!line.empty())
                    log_.info(line);
                from = end + 1;
            }
        }
    }
    if (!storyPanel_.isOpen())
        return;
    ImGui::SetNextWindowDockID(centralNode, ImGuiCond_FirstUseEver); // beside the scene tabs
    const std::string story = storyPanel_.story();
    const StoryPanel::Request request = storyPanel_.draw(fonts_.mono);
    if (!request.saveError.empty())
        log_.error(request.saveError);
    if (request.openInCodeEditor)
        codeEditor_.open(codeEditorCommand(), {{projectPath("dialogue/" + story + ".ink"), request.line}});
    if (!storyPanel_.isOpen()) // its close button
    {
        storyCompiler_.follow("", "", "");
        problemsPanel_.set("Story", {});
    }
}

void EditorApp::loadStrings()
{
    strings_.close();
    stringsErrors_.clear();
    const std::string path = projectPath("strings.csv");
    std::error_code ec;
    if (project_.isOpen() && std::filesystem::exists(utf8Path(path), ec) && !strings_.load(path, stringsErrors_))
        for (const std::string &e : stringsErrors_)
            log_.warning(e);
}

void EditorApp::openStrings()
{
    stringsPanel_.open();
    ImGui::SetWindowFocus(StringsPanel::WINDOW_ID); // its tab to the front, if it was open already
}

void EditorApp::saveStrings()
{
    std::string error;
    if (!strings_.save(error))
        log_.error(error);
}

void EditorApp::drawStrings(ImGuiID centralNode)
{
    if (!stringsPanel_.isOpen())
        return;
    ImGui::SetNextWindowDockID(centralNode, ImGuiCond_FirstUseEver); // beside the scene tabs
    const StringsPanel::Request request = stringsPanel_.draw(strings_, stringsErrors_, fonts_.mono);
    if (request.create)
    {
        strings_.create(projectPath("strings.csv"));
        saveStrings();
        project_.rescan();
    }
    if (request.reload)
        loadStrings();
    if (request.openInCodeEditor)
        codeEditor_.open(codeEditorCommand(), {{projectPath("strings.csv"), 1}});
    if (request.save)
        saveStrings();
    if (!request.renamedFrom.empty())
        renameKeyInScenes(request.renamedFrom, request.renamedTo);
    if (!stringsPanel_.isOpen()) // its close button
        saveStrings();
}

void EditorApp::syncPreviewLanguage()
{
    if (!project_.isOpen())
        return;
    std::vector<std::string> problems;
    const std::string chosen = settings_.previewLanguage(project_.folder());
    if (previewLanguage_.sync(strings_.isOpen() ? &strings_.table() : nullptr, strings_.revision(), chosen, problems))
    {
        for (const std::string &p : problems)
            log_.warning("The canvas shows the keys: " + p);
        if (canvas_.dragging())
            canvas_.cancelDrag(*preview_);
        previewDoc_ = nullptr; // Labels translate as they enter: the preview is built again
        // The inspector's key suggestions, with their text in the language shown.
        std::vector<std::pair<std::string, std::string>> &keys = inspectorChoices_.stringKeys;
        keys.clear();
        if (strings_.isOpen())
        {
            int shown = 0;
            for (int l = 0; l < strings_.languageCount(); l++)
                if (strings_.table().languages[size_t(l)] == previewLanguage_.language())
                    shown = l;
            for (int r = 0; r < strings_.rowCount(); r++)
                keys.emplace_back(strings_.table().rows[size_t(r)].key,
                                  strings_.missing(r, shown) ? strings_.text(r, 0) : strings_.text(r, shown));
            std::sort(keys.begin(), keys.end());
        }
    }
    canvas_.setLanguages(strings_.isOpen() ? strings_.table().languages : std::vector<std::string>(),
                         previewLanguage_.language());
}

// A key renamed in the Strings panel: Labels showing it follow, in open scenes through their
// documents (undoable there), in the others on disk. Code is only reported.
void EditorApp::renameKeyInScenes(const std::string &from, const std::string &to)
{
    const TypeCatalog &catalog = assets_.catalog();
    auto isLabel = [&](const std::string &type) { return catalog.isA(type, "Label"); };
    std::vector<std::string> open, changed, errors;
    for (int i = 0; i < scenes_.count(); i++)
    {
        SceneDocument &doc = scenes_.at(i);
        if (doc.untitled())
            continue;
        open.push_back(doc.sceneName());
        if (std::unique_ptr<CommandGroup> command = keyRenameCommand(doc.file(), from, to, isLabel))
        {
            doc.execute(std::move(command));
            changed.push_back(doc.sceneName() + " (open: unsaved)");
        }
    }
    for (const std::string &name : renameKeyInSceneFiles(project_.folder(), from, to, isLabel, open, errors))
        changed.push_back(name);
    for (const std::string &e : errors)
        log_.error(e);
    if (changed.empty())
        log_.info("Renamed the key " + from + " to " + to + "; no scene's Label used it");
    else
    {
        std::string list;
        for (const std::string &c : changed)
            list += (list.empty() ? "" : ", ") + c;
        log_.info("Renamed the key " + from + " to " + to + " in " + list);
    }
    for (const std::string &place : keyLiterals(project_.folder(), from))
        log_.warning(place + ": the code still names " + from + " (rename it there to " + to + ")");
    saveStrings(); // the scenes on disk name the new key now: so must the file the build reads
}

void EditorApp::openProblem(const BuildProblem &problem)
{
    const std::string path = buildProblemPath(project_.folder(), problem);
    const std::string scenes = project_.folder() + "/scenes/", suffix = ".scene.json";
    if (path.rfind(scenes, 0) == 0 && path.size() > scenes.size() + suffix.size() &&
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
    {
        // A problem inside an instance is in the instanced scene (if that is a scene file: maps and
        // models are scenes too, without one to open).
        std::string scene = path.substr(scenes.size(), path.size() - scenes.size() - suffix.size());
        const std::string inside = problemScene(problem);
        const bool insideOpens = !inside.empty() && std::filesystem::exists(utf8Path(project_.scenePath(inside)));
        if (insideOpens)
            scene = inside;
        openScene(scene);
        SceneDocument *doc = scenes_.find(project_.scenePath(scene));
        if (doc && (inside.empty() || insideOpens))
            if (const ProblemNode at = problemNode(problem, doc->file()); at.node >= 0)
                doc->select(at.node, at.inner);
        return;
    }
    if (!std::filesystem::exists(utf8Path(path)))
    {
        log_.warning("There is no " + path);
        return;
    }
    if (storyPanel_.isOpen() && path == projectPath("dialogue/" + storyPanel_.story() + ".ink"))
    {
        storyPanel_.goToLine(problem.line); // the story's own text, in its panel
        return;
    }
    codeEditor_.open(codeEditorCommand(), {{path, std::max(problem.line, 1)}});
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
    if (doc.untitled())
    {
        requestSaveAs(doc, AfterSaveAs::Nothing);
        return;
    }
    if (!doc.isDirty())
        return;
    std::string error;
    if (doc.save(error))
    {
        log_.info("Saved " + doc.path());
        watcher_.markSeen({doc.path()}); // the editor's own write: nothing to reload a second later
    }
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
    animationPanel_.saveAll(log_); // animation files aren't asked about: they are saved
    for (int i = 0; i < scenes_.count(); i++)
        if (scenes_.at(i).isDirty())
            closing_.push_back(&scenes_.at(i));
    if (closing_.empty())
        running_ = false;
    else
        quitAfterClosing_ = true;
}

// --- Drawing ---------------------------------------------------------------------------------------

void EditorApp::drawProjectWindows()
{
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
        editor_metrics::betweenGroups();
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
    const bool remoteShown = treePanel_.showingRemote();
    // The inspector: the node selection, or the file clicked in the FileSystem panel since.
    if (active && (active != inspectedDoc_ || active->selections != inspectedSelections_))
        inspectFile_ = false;
    inspectedDoc_ = active;
    inspectedSelections_ = active ? active->selections : 0;
    const ProjectFileEntry *inspectedFile = inspectFile_ ? fileSystem_.selectedEntry() : nullptr;
    inspectorAnimating_ = false;
    if (remoteShown)
        remoteInspector_.draw(remote_, assets_.catalog(), inspectorChoices_, fonts_.sansBold);
    else if (inspectedFile)
    {
        ImGui::Begin("Inspector");
        if (std::optional<FileSystemAction> file = assetInspector_.draw(
                *inspectedFile, projectPath(inspectedFile->path), assets_, *canvasTextures_, assetAudio_,
                inspectorChoices_, fonts_.sansBold))
            fileAction(*file, open);
        if (const std::optional<ConvertedMaterial> material = assetInspector_.takeChangedMaterial())
            materialPreviewed_ = previewMaterial(*material);
        std::vector<std::string> written = assetInspector_.takeWrittenFiles();
        // A material the assets don't hold as written: left to the watcher, which converts them again.
        if (!materialPreviewed_ || assetLoader_.busy())
            std::erase_if(written, [](const std::string &p) { return projectFileKind(p) == ProjectFileKind::Material; });
        if (!written.empty())
            watcher_.markSeen(written);
        inspectorAnimating_ = assetInspector_.animating();
        outlineFocusedPanel();
        ImGui::End();
    }
    else
    {
        inspector_.keying = animationPanel_.keying(active);
        inspector_.draw(active, assets_.catalog(), inspectorChoices_, sources, fonts_.sansBold);
        if (inspector_.keyRequest)
            animationPanel_.keyProperty(inspector_.keyRequest->nodePath, inspector_.keyRequest->type,
                                        inspector_.keyRequest->property, inspector_.keyRequest->value, log_);
        inspector_.keyRequest.reset();
    }
    // Signals and Groups: tabs beside the Inspector (they join the Inspector's tabs the first time).
    const ImGuiWindow *inspectorWindow = ImGui::FindWindowByName("Inspector");
    if (inspectorWindow && inspectorWindow->DockId)
        ImGui::SetNextWindowDockID(inspectorWindow->DockId, ImGuiCond_FirstUseEver);
    if (std::optional<SignalsPanelOpen> code = signalsPanel_.draw(active, assets_.catalog(), sources))
        codeEditor_.open(codeEditorCommand(), {{projectPath(code->file), code->line}});
    if (inspectorWindow && inspectorWindow->DockId)
        ImGui::SetNextWindowDockID(inspectorWindow->DockId, ImGuiCond_FirstUseEver);
    groupsPanel_.draw(active, sources);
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
    // Animation: a tab beside Output (it joins Output's tabs the first time).
    if (const ImGuiWindow *output = ImGui::FindWindowByName("Output"); output && output->DockId)
        ImGui::SetNextWindowDockID(output->DockId, ImGuiCond_FirstUseEver);
    animationPanel_.draw({active, assets_.catalog(), inspectorChoices_, sources, keyframes_,
                          project_.isOpen() ? project_.folder() : "", log_});
    drawProblems();
    drawStory(central ? central->ID : dockspace);
    drawStrings(central ? central->ID : dockspace);
    if (std::optional<std::string> page = docsPanel_.draw(assets_.catalog(), central ? central->ID : dockspace, fonts_))
        openExternally(engineFolder_ + "/docs/learning/" + *page);
    if (project_.isOpen())
    {
        std::vector<std::string> startScenes = project_.sceneNames();
        for (const std::string &m : assets_.convertedSceneNames())
            startScenes.push_back(m);
        std::sort(startScenes.begin(), startScenes.end());
        if (projectSettings_.draw(startScenes, alongsideChoice_.choices, log_))
        {
            std::string error;
            if (!project_.reloadSettings(error))
                log_.error(error);
            applyProjectLimits();
            refreshChoices(); // the collision layers' names
        }
    }
    if (animationPanel_.takeLibraryChanged())
        animationPreview_.stop(); // its player may hold an animation of the library replaced
    if (animationPreview_.takeResetRequest() || particlesPreview_.takeResetRequest() ||
        animationPanel_.takePreviewReset())
        previewDoc_ = nullptr; // Stop: rebuilt below, as the scene shows it
    syncPreviewLanguage();
    syncPreview();
    animationPreview_.step(*preview_, ImGui::GetIO().DeltaTime);
    particlesPreview_.step(*preview_, ImGui::GetIO().DeltaTime);
    animationPanel_.applyPreview(previewDoc_, *preview_, keyframes_);
    drawSceneTabs(central ? central->ID : dockspace);
    modelPreview_->endFrame(); // its scene goes when the Inspector stops showing it
    canvasTextures_->endFrame();
    if (!open.empty())
        openScene(open);
}

void EditorApp::frame()
{
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    // The Story panel's text editor isn't an ImGui text field, so the app's shortcuts would take
    // its keys (Ctrl+Z, Ctrl+S): while it has the keyboard they stand down.
    if (!storyPanel_.textFocused() && !stringsPanel_.focused())
        commands_.handleShortcuts();
    pollToolchainInstall();
    // One build at a time in the game's folder: the types update waits for Play's build,
    // and Play for a types update.
    if (project_.isOpen() && runner_.state() != GameRunner::State::Building)
        pollRegistry();
    if (pendingPlay_ && !registry_.running())
    {
        startPlay(*pendingPlay_);
        pendingPlay_.reset();
    }
    runner_.poll(log_);
    pollRemote();
    if (std::optional<std::string> mac = runner_.takeSentDsi())
    {
        settings_.setDsiMac(project_.folder(), *mac);
        settings_.save();
        dsiWatch_.ensureWatching(*mac, log_);
    }
    if (project_.isOpen())
        pollOutsideChanges();
    if (std::optional<ConvertedAssets> converted = assetLoader_.poll())
        swapAssets(std::move(*converted));
    for (const std::string &e : codeEditor_.poll())
        log_.error(e);

    if (project_.isOpen())
        drawProjectWindows();
    else
    {
        drawMenus();
        drawProjectList();
    }

    palette_.draw(commands_);
    drawNodeDialogs();
    editorSettings_.draw(settings_, window_, toolchain_, engineFolder_);
    if (editorSettings_.takeToolchainChanged())
        findToolchain();
    if (editorSettings_.takeScanFoldersChanged() && !project_.isOpen())
        refreshProjectList(true);
    if (std::optional<QuickOpenEntry> chosen = quickOpen_.draw())
    {
        if (chosen->script)
            codeEditor_.open(codeEditorCommand(), {{projectPath(chosen->path), 1}});
        else
            openScene(chosen->path);
    }
    drawUnsavedDialog();
    drawRemoveToolchainDialog();
    drawLastCrashDialog();
    drawBuildRefusedDialog();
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
    ImGui::DockBuilderDockWindow(GroupsPanel::WINDOW_ID, right);
    ImGui::DockBuilderDockWindow("Output", bottom);
    ImGui::DockBuilderDockWindow(ProblemsPanel::WINDOW_ID, bottom);
    for (int i = 0; i < scenes_.count(); i++) // the open scenes' tabs, in the middle again
        ImGui::DockBuilderDockWindow(tabTitle(scenes_.at(i)).c_str(), centre);
    ImGui::DockBuilderFinish(dockspace);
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
        const std::string title = tabTitle(doc);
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
            if (doc.nodeCount() == 0)
                ImGui::TextDisabled("An empty scene: choose its root in the Scene panel.");
            else if (assetLoader_.busy() && &doc != previewDoc_)
                drawAssetLoadNotice(assetLoader_.progress()); // a first load: no preview yet
            else if (&doc == previewDoc_)
            {
                const ProjectFile &project = project_.settings();
                canvas_.draw(doc, *preview_, *canvasTextures_, previewProblems_, fonts_.mono, alongsideChoice_,
                             project.hasScreenPlan ? project.screenPlan : ScreenPlanSpec{});
                if (assetLoader_.busy())
                    drawAssetLoadLine(assetLoader_.progress()); // a reload: the old assets until the swap
                if (std::optional<std::string> beside = canvas_.takeAlongsideChoice())
                {
                    settings_.setAlongsideScene(project_.folder(), doc.sceneName(), *beside);
                    settings_.save();
                    syncAlongside(true);
                }
                if (std::optional<std::string> language = canvas_.takeLanguageChoice())
                {
                    settings_.setPreviewLanguage(project_.folder(), *language);
                    settings_.save();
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
    ImGui::Text("%s has unsaved changes.", doc.tabName().c_str());
    // An untitled scene is saved under a name given here.
    std::string problem;
    if (doc.untitled())
    {
        if (ImGui::IsWindowAppearing())
        {
            closingName_.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20);
        textInput("##name", closingName_, ImGuiInputTextFlags_None, "The scene's name");
        problem = newSceneProblem(closingName_);
        ImGui::TextDisabled("scenes/%s.scene.json", closingName_.c_str());
        if (!problem.empty() && !closingName_.empty())
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::ERR), "%s", problem.c_str());
    }
    ImGui::Spacing();
    enum class Answer { None, Save, Discard, Cancel } answer = Answer::None;
    ImGui::BeginDisabled(!problem.empty());
    if ((ImGui::Button("Save") || ImGui::IsKeyPressed(ImGuiKey_Enter)) && problem.empty())
        answer = Answer::Save;
    ImGui::EndDisabled();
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
        listAfterClosing_ = false;
        ImGui::CloseCurrentPopup();
    }
    else if (answer != Answer::None)
    {
        if (answer == Answer::Save)
        {
            if (doc.untitled())
                saveUntitled(doc, closingName_);
            else
                saveScene(doc);
            if (doc.isDirty()) // the save failed: stop and let the message be read
            {
                closing_.clear();
                quitAfterClosing_ = false;
                listAfterClosing_ = false;
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
                return;
            }
        }
        closing_.pop_front();
        closingName_.clear(); // the next untitled scene's name starts empty
        if (!quitAfterClosing_)
            closeScene(doc);
        if (closing_.empty())
        {
            ImGui::CloseCurrentPopup();
            if (quitAfterClosing_)
                running_ = false;
            else if (std::exchange(listAfterClosing_, false))
                closeProject();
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
        title = doc->tabName() + (doc->isDirty() ? "*" : "") + " - " + title;
    if (title != title_)
    {
        SDL_SetWindowTitle(window_, title.c_str());
        title_ = title;
    }
}

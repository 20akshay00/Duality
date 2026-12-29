// EditorApp: the editor program (docs/editor-plan.md): an SDL3 window drawn with
// Dear ImGui (docking), the open project, the open scenes (one tab each), the
// panels, the commands and their shortcuts, and the per-user settings.
//
// Each frame: events -> ImGui frame -> global shortcuts -> dock space, menus,
// panels, scene tabs, dialogs -> render. Panels read the documents every frame
// (immediate mode) and change them only through commands (editor/document/).

#pragma once

#include "editor/widgets/app_command_list.h"
#include "editor/app/code_editor.h"
#include "editor/app/command_palette.h"
#include "editor/app/editor_settings.h"
#include "editor/app/editor_settings_window.h"
#include "editor/output_log/crash_report_folder.h"
#include "editor/output_log/output_log.h"
#include "editor/canvas/preview/animation_preview.h"
#include "editor/canvas/preview/particles_preview.h"
#include "editor/canvas/canvas_panel.h"
#include "editor/canvas/preview/canvas_textures.h"
#include "editor/canvas/view_3d/model_preview.h"
#include "editor/canvas/preview/preview_scene.h"
#include "editor/document/open_scenes/open_scenes.h"
#include "editor/panels/scene/add_node_dialog.h"
#include "editor/panels/output/dsi_panel.h"
#include "editor/panels/scene/attach_script_dialog.h"
#include "editor/panels/assets/quick_open_dialog.h"
#include "editor/panels/scene/inspector_panel.h"
#include "editor/panels/scene/remote_inspector.h"
#include "editor/panels/scene/instance_scene_dialog.h"
#include "editor/panels/output/output_panel.h"
#include "editor/panels/assets/asset_inspector.h"
#include "editor/panels/scene/animation_panel.h"
#include "editor/panels/assets/file_system_panel.h"
#include "editor/panels/docs_panel.h"
#include "editor/panels/output/problems_panel.h"
#include "editor/panels/story/story_panel.h"
#include "editor/panels/strings/strings_panel.h"
#include "editor/project/strings/string_sheet.h"
#include "editor/canvas/preview/preview_language.h"
#include "editor/panels/scene/groups_panel.h"
#include "editor/panels/scene/signals_panel.h"
#include "editor/panels/project_settings_window.h"
#include "editor/project/builds/dsi_watch.h"
#include "editor/project/builds/game_runner.h"
#include "editor/project/game_folder/project_watcher.h"
#include "editor/canvas/preview/asset_audio.h"
#include "editor/canvas/preview/sound_preview.h"
#include "editor/panels/scene/scene_tree_panel.h"
#include "editor/panels/project_list_view.h"
#include "editor/project/game_folder/editor_project.h"
#include "editor/project/node_types/asset_loader.h"
#include "editor/project/node_types/project_assets.h"
#include "editor/project/builds/registry_refresh.h"
#include "editor/project/game_folder/view_templates.h"
#include "editor/project/builds/toolchain_install.h"
#include "duality/asset_pipeline/scenes/runtime_keyframes.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

class EditorApp
{
public:
    // `projectFolder`: a game folder to open at start ("" for none). `crashTest`: crash on purpose
    // once the crash handler is in, before any window (--crash-test, tools/crash_test.sh).
    int run(const std::string &projectFolder, bool crashTest = false);

private:
    // The default panel layout's version: a saved layout of another is rebuilt (2: the
    // FileSystem panel replaced the Scenes list).
    static constexpr int LAYOUT_VERSION = 2;

    bool init();
    void finishTypeBuild();
    void shutdown();
    void registerCommands();
    void registerViewTemplateCommands(); // the Templates menu: needs the engine folder
    void addViewTemplate(const ViewTemplateFolder &folder, const ViewTemplate &view);
    void frame();

    void openProject(const std::string &folder);
    // The project list (docs/editor-plan.md, section 11): shown over the window while no game is open.
    void requestProjectList(); // File > Project list...: asks about unsaved scenes, then closeProject
    void closeProject();       // every scene closed, nothing of the game kept: the list shows
    void refreshProjectList(bool scan); // the rows read again; `scan`: the scan folders searched first
    void drawProjectList();
    void projectListAction(const ProjectListAction &action);
    void drawProjectWindows(); // the open game's panels and canvas
    void chooseProjectFolder(); // the OS's folder dialog; the answer arrives later (pollDialogs)
    void pollDialogs();
    // The preview with a material as the Inspector is editing it. False: it needs the assets reloaded.
    bool previewMaterial(const ConvertedMaterial &material);
    bool materialPreviewed_ = false; // the last edited one is in the assets
    void loadAssets();  // starts converting the project's art, fonts, maps and models (assetLoader_)
    void swapAssets(ConvertedAssets converted); // a finished conversion registered, the preview rebuilt
    void unloadPreviews(); // the previews' nodes use the assets: before the assets change
    void reloadTypes();      // after a `build registry`: the catalog and the game types, the preview rebuilt
    void pollRegistry();     // the source watcher's news, every frame
    void refreshChoices(); // the names the inspector offers (after assets load, a scene is made)
    void applyProjectLimits(); // the game's scene and frame memory, for the preview (project.json's limits)
    // A scene's text by name, for instances: an open one as in its tab, else its file, else a map.
    std::optional<std::string> sceneText(const std::string &name);
    void syncPreview(); // the preview shows the active scene as it is now
    // The scene beside a one-screen active scene (its choice in the settings), loaded on the
    // other engine; and which one-screen scenes there are to choose from.
    void syncAlongside(bool force);
    void openScene(const std::string &sceneName);
    void closeScene(SceneDocument &doc);
    // Node commands on the active scene's selection (the tree panel's menu, shortcuts).
    SceneDocument *editableSelection(); // the active scene, if its selection is one of its own nodes
    void drawNodeDialogs();
    // The names the instance `node`'s scene gives the children at `inner` inside it (none if it isn't
    // an instance): a node added there is named otherwise.
    std::vector<std::string> insideNamesAt(const SceneDocument &doc, int node, const std::string &inner);
    void drawSaveBranchDialog(); // Save branch as scene: the new scene's name
    bool saveBranchOpening_ = false;
    std::string saveBranchName_;
    // Scripts (section 5.4) and the code editor (5.10).
    const CatalogType *selectedScript(); // the selection's game type, if its file is known
    void openScript(const CatalogType &type);
    std::string attachProblem(const AttachScriptChoice &choice) const;
    void attachScript(const AttachScriptChoice &choice);
    std::string projectPath(const std::string &path) const; // a path from the project folder, made whole
    std::string codeEditorCommand() const;
    void openQuickOpen(); // the scenes and source files, into the quick open dialog
    // What the FileSystem panel asked for; a scene to open goes to `openScene`.
    void fileAction(const FileSystemAction &action, std::string &openScene);
    // Rename or move a file or folder, then update the scenes that name its assets.
    void moveFile(const std::string &from, const std::string &to, bool rename);
    // The open scene whose file is `path` or inside folder `path`, if any (it can't be moved).
    SceneDocument *openSceneIn(const std::string &path);
    // Play (section 5.13): save the open scenes, build, run on the chosen target.
    void play(bool thisScene);
    void startPlay(const PlayRequest &request); // every Play but an export and a restart
    PlayRequest playRequest(bool thisScene);
    // Settings without an emulator list: melonDS's and DeSmuME's default paths filled in.
    void fillDefaultEmulatorPaths();
    void chooseExportFolder();        // the OS's folder dialog, then the export (pollDialogs)
    void drawPlayButtons();           // in the menu bar
    void drawProblems();              // the panel, fed by Play's build and the types update
    void openProblem(const BuildProblem &problem);
    // Files dragged in from the file manager (SDL's drop events), copied into the project.
    void dropEvent(const SDL_Event &event);
    bool movingOnItsOwn() const; // something animates without input: no idle waiting (run())
    bool inspectorAnimating_ = false; // the Inspector shows a file that animates (a sprite's frames)
    void importDropped();
    // A file or folder (absolute) in the system's program for it.
    void openExternally(const std::string &path);
    std::string newSceneProblem(const std::string &name) const;
    // Scenes without a file (docs/editor-plan.md, section 11, P3): a new scene is an untitled tab
    // whose root the Scene panel offers; saving it asks its name.
    void newScene();
    std::string tabTitle(const SceneDocument &doc) const; // its window's title, the id kept across a save as
    void saveScene(SceneDocument &doc); // an untitled one asks its name (Save as)
    enum class AfterSaveAs
    {
        Nothing,
        Play,          // Play, asked again once the scene has its file
        PlayThisScene,
    };
    void requestSaveAs(SceneDocument &doc, AfterSaveAs after);
    void drawSaveAsDialog();
    bool saveUntitled(SceneDocument &doc, const std::string &name); // false: the log says why
    SceneDocument *saveAsDoc_ = nullptr;
    AfterSaveAs afterSaveAs_ = AfterSaveAs::Nothing;
    bool saveAsOpening_ = false;
    std::string saveAsName_;
    std::string closingName_; // the unsaved-changes question's name field, for an untitled scene
    // Play in a game with no start scene: use the active one? (then Play again).
    void drawStartSceneQuestion();
    bool startSceneAsked_ = false;
    std::string startSceneOffer_;
    void requestClose(SceneDocument &doc); // asks first if it has unsaved changes
    void requestQuit();

    void buildDefaultLayout(ImGuiID dockspace);
    void drawMenus();
    void drawSceneTabs(ImGuiID centralNode);
    void drawUnsavedDialog();
    void updateWindowTitle();
    void applyScale();        // the style and sizes for the display's scale times the UI scale
    void setWindowIcon();

    SDL_Window *window_ = nullptr;
    SDL_Renderer *renderer_ = nullptr;
    bool running_ = true;
    bool resetLayout_ = false;
    std::string layoutPath_; // ImGui keeps a pointer to it
    float displayScale_ = 1.0f;
    float pendingUiScale_ = 0; // a new UI scale, applied before the next frame
    monitor_style::Fonts fonts_;

    EditorSettings settings_;
    EditorProject project_;
    OpenScenes scenes_;
    OutputLog log_;
    AppCommandList commands_;
    CommandPalette palette_;
    AddNodeDialog addDialog_;
    InstanceSceneDialog instanceDialog_;
    AttachScriptDialog attachDialog_;
    QuickOpenDialog quickOpen_;
    CodeEditor codeEditor_;
    SceneTreePanel treePanel_;
    InspectorPanel inspector_;
    RemoteInspector remoteInspector_;
    RemoteScene remote_; // the running game's trees during Play on the PC host (F12b)
    RegistryRefresh registry_;
    bool engineCompileSaid_ = false; // Output has the note that this types build compiles the engine
    FileSystemPanel fileSystem_;
    ProjectSettingsWindow projectSettings_;
    EditorSettingsWindow editorSettings_;
    ProjectListView projectList_;
    ProjectScan projectScan_;
    ToolchainReport toolchain_; // the toolchain builds use (toolchain_finder.h)
    ToolchainInstall toolchainInstall_; // installs or removes duality's own (toolchain_install.h)
    bool removeToolchainAsked_ = false; // Remove toolchain's question is showing
    bool crashTest_ = false;
    CrashReportFolder crashReports_;  // build/crash-reports/ (crash_report_folder.h)
    std::string lastCrashReport_;     // a report from an earlier session, offered once; "" when none
    void installCrashHandler(const std::tm &started);
    void drawLastCrashDialog();
    // Why Play or Export couldn't start, shown in a dialog until it is closed.
    enum class BuildRefusal : unsigned char
    {
        None,
        ToolchainBusy, // duality's toolchain is being installed or removed
        NoToolchain,   // no toolchain works (toolchain_ says where it looked)
    };
    BuildRefusal buildRefused_ = BuildRefusal::None;
    void pollToolchainInstall();        // every frame: an install or removal that ended
    void pollRemote();                  // every frame: the running game's Remote tree (remote_scene.h)
    void drawRemoveToolchainDialog();
    void drawBuildRefusedDialog();
    AssetInspector assetInspector_;
    AssetAudio assetAudio_;
    SoundPreview soundPreview_{assetAudio_}; // an AudioStreamPlayer's sound, played from the Inspector
    // The inspector shows the file selected in the FileSystem panel, until a node is selected
    // (any select() on the active scene: SceneDocument::selections).
    bool inspectFile_ = false;
    const SceneDocument *inspectedDoc_ = nullptr;
    uint64_t inspectedSelections_ = 0;
    OutputPanel outputPanel_;
    ProblemsPanel problemsPanel_;
    // The Story panel and the compiles that feed it (story_panel.h, story_compiler.h).
    StoryPanel storyPanel_;
    StoryCompiler storyCompiler_;
    void openStory(const std::string &story);
    void drawStory(ImGuiID centralNode); // every frame: a finished compile, the panel
    // The game's strings.csv (string_sheet.h), edited in the Strings panel, previewed by the canvas in
    // the language its toolbar picks (preview_language.h), its keys suggested by the inspector.
    StringSheet strings_;
    std::vector<std::string> stringsErrors_; // why strings.csv can't be read (the sheet is then closed)
    StringsPanel stringsPanel_;
    PreviewLanguage previewLanguage_;
    void loadStrings(); // opening a game, and strings.csv changed outside
    void openStrings();
    void saveStrings();
    void drawStrings(ImGuiID centralNode);
    void syncPreviewLanguage(); // every frame, before the preview: rebuilt when the text it shows changed
    void renameKeyInScenes(const std::string &from, const std::string &to);
    SignalsPanel signalsPanel_;
    GroupsPanel groupsPanel_;
    AnimationPanel animationPanel_; // keyframe animations, a tab beside Output
    DocsPanel docsPanel_;
    void showDocs(); // F1: the Docs panel at the hovered toolbar control, else the selected node's type
    void findToolchain(); // looks again, and gives the builds what it found
    // False, with the reason in the log, when no toolchain works; a space in a folder is a warning.
    bool toolchainReady();
    // The active scene's configuration warnings, worked out again when it or the types change.
    std::vector<std::vector<std::string>> sceneWarnings_;
    const SceneDocument *warningsDoc_ = nullptr;
    uint64_t warningsRevision_ = 0;
    int typesVersion_ = 0, warningsTypesVersion_ = -1; // typesVersion_: counts loads of the catalog
    void updateSceneWarnings(SceneDocument *active, const SceneTextSource &sources);

    // The canvas (editor/canvas): the active scene in the engine, and its assets.
    std::string engineFolder_;
    std::vector<ViewTemplateFolder> viewTemplates_; // templates/*/template.json, read at start
    ProjectAssets assets_;
    // Converts on a worker thread; the preview keeps the old assets (or shows the notice) until
    // swapAssets registers the new ones.
    AssetLoader assetLoader_{[](const AssetLoadRequest &r, AssetLoadProgress &p) {
                                 return ProjectAssets::convert(r.projectFolder, r.engineFolder, &p);
                             },
                             &ProjectAssets::beforeConvert};
    uint64_t assetLoadStartedAt_ = 0; // SDL ticks
    bool typesReadAtLoadStart_ = false;
    std::unique_ptr<PreviewScene> preview_; // large (scene memory): on the heap
    std::unique_ptr<CanvasTextures> canvasTextures_;
    CanvasPanel canvas_;
    const SceneDocument *previewDoc_ = nullptr; // what the preview holds
    uint64_t previewRevision_ = 0;
    AnimationPreview animationPreview_;         // an animation the Inspector plays in the preview
    ParticlesPreview particlesPreview_;         // a Particles2D the Inspector plays in the preview
    RuntimeKeyframes keyframes_;                // the game's keyframe animations, the panel's edits unsaved
    std::unique_ptr<PreviewScene> alongside_;  // the scene beside it (a one-screen scene), or empty
    std::unique_ptr<ModelPreview> modelPreview_; // a model selected in the FileSystem panel, turning
    CanvasAlongside alongsideChoice_;           // its name, the choices, and alongside_ once loaded
    std::vector<std::string> previewProblems_;
    // sceneText's copies of the scene files on disk (by path), with the time they were read at.
    struct DiskSceneText
    {
        std::filesystem::file_time_type time;
        std::string text;
    };
    std::map<std::string, DiskSceneText> diskSceneTexts_;
    InspectorChoices inspectorChoices_;

    SceneDocument *focusScene_ = nullptr;   // a tab to bring to the front next frame
    std::deque<SceneDocument *> closing_;   // scenes waiting for "save changes?" answers
    bool quitAfterClosing_ = false;
    bool listAfterClosing_ = false;          // the unsaved scenes answered: back to the project list
    std::string title_;

    // The folder dialog answers on another thread on some systems.
    std::mutex dialogMutex_;
    std::optional<std::string> chosenFolder_;

    GameRunner runner_;
    DsiWatch dsiWatch_; // Project > Watch the DSi (docs/learning/remote-run.html)
    DsiPanel dsiPanel_; // its frame figures
    // Play's question for the DSi target (which DSi, its pairing code), while the runner waits.
    void drawDsiQuestion();
    int dsiChoice_ = 0;
    char dsiCode_[8] = "";
    bool dsiQuestionShown_ = false;
    ProjectWatcher watcher_;
    void pollOutsideChanges(); // files changed outside the editor: reload what shows them
    PlayRequest played_;                  // the last Play, for a restart
    std::vector<std::string> playedPlace_; // the host's arguments for where its last restart began
    void restartGame();                   // the game just rebuilt, in the scene it was in
    std::optional<PlayRequest> pendingPlay_; // waits for a types update (one build at a time)
    std::optional<std::string> chosenExportFolder_; // guarded by dialogMutex_

    // A drop from the file manager: its files, and where on the window it ended.
    std::vector<std::string> droppedFiles_;
    ImVec2 dropPoint_{};
};

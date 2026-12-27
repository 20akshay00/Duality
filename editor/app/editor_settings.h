// EditorSettings: what the editor remembers per user (not per game): the project list's records
// (project_list.h) and scan folders, the paths of the code editor and the emulators (EditorSettingsWindow), the UI scale. Kept in the OS's folder for an application's settings
// (SDL_GetPrefPath: %APPDATA%\duality\editor on Windows, ~/.local/share/... on
// Linux, ~/Library/Application Support/... on macOS), with the panel layout
// (ImGui's layout.ini) beside it.

#pragma once

#include "editor/project/builds/emulator_command.h"
#include "editor/project/builds/play_target.h"
#include "editor/project/builds/toolchain_finder.h"
#include "editor/project/project_list/project_list.h"

#include <map>
#include <string>
#include <vector>

// Play's debug options for the PC host (its command line: platform/pc/host_options.h).
struct PlayOptions
{
    bool shapes = false; // collision shapes on (F2 in the game)
    bool paused = false; // stop after the first frame (F6 resumes, F7 steps)
    bool muted = false;
    bool monitor = false; // the resource monitor open from the start (F4 in the game)
    bool restartOnSave = false; // a saved script rebuilds the running game and restarts it in its scene
    bool twoPlayers = false; // two games in two windows, which find each other (LocalSession)
    int scale = 0;       // the window's size, 1 to 4; 0: the host's default (3)
};

class EditorSettings
{
public:
    void load(); // missing or broken settings: the defaults
    void save() const;

    const std::string &folder() const { return folder_; } // ends in a separator; "" if SDL has none
    std::string layoutPath() const { return folder_.empty() ? "" : folder_ + "layout.ini"; }

    // The project list: every game it knows, with when each was last opened, favourites and tags.
    const std::vector<KnownProject> &projects() const { return projects_; }
    std::vector<KnownProject> &projects() { return projects_; }
    // A game opened now (`now`: seconds since 1970): added if new, and no longer a removed one.
    void projectOpened(const std::string &folder, int64_t now);
    // Out of the list (its files stay); scans skip it until Rescan.
    void removeProject(const std::string &folder);
    // The most recently opened game, "" for none.
    std::string lastProject() const;
    // The folders the list scans for games, and the games taken out by hand that scans skip.
    const std::vector<std::string> &scanFolders() const { return scanFolders_; }
    void setScanFolders(const std::vector<std::string> &folders) { scanFolders_ = folders; }
    const std::vector<std::string> &removedProjects() const { return removedProjects_; }
    void clearRemovedProjects() { removedProjects_.clear(); }
    // At launch without a folder: the project list (true, the default), or the last game.
    bool startInProjectList() const { return startInProjectList_; }
    void setStartInProjectList(bool on) { startInProjectList_ = on; }

    // The line that opens a file at a line (code_editor.h); "" for the default.
    const std::string &codeEditorCommand() const { return codeEditor_; }
    void setCodeEditorCommand(const std::string &command) { codeEditor_ = command; }

    // The emulators Play can use, in the Play menu's order. Settings without a list (new, or
    // from before it) give melonDS and DeSmuME with the paths set then, or "" where none was:
    // the editor fills those in (needsDefaultEmulatorPaths).
    const std::vector<EmulatorEntry> &emulators() const { return emulators_; }
    void setEmulators(const std::vector<EmulatorEntry> &emulators) { emulators_ = emulators; }
    bool needsDefaultEmulatorPaths() const { return needsDefaultEmulatorPaths_; }
    // The emulator Play's Emulator target uses, by name (findEmulator falls back to the first).
    const std::string &playEmulator() const { return playEmulator_; }
    void setPlayEmulator(const std::string &name) { playEmulator_ = name; }
    // Where Play runs the game.
    PlayTarget playTarget() const { return playTarget_; }
    void setPlayTarget(PlayTarget target) { playTarget_ = target; }
    // The DSi (its MAC) a project's Play sent to last, "" for none (docs/learning/remote-run.html, D10).
    std::string dsiMac(const std::string &project) const;
    void setDsiMac(const std::string &project, const std::string &mac) { dsiByProject_[project] = mac; }
    // The language the canvas previews (strings.csv's code), per project folder; "" for the first.
    std::string previewLanguage(const std::string &project) const;
    void setPreviewLanguage(const std::string &project, const std::string &code) { languageByProject_[project] = code; }

    // The toolchain's folders set by hand (Paths); an empty one is found automatically.
    const ToolchainPaths &toolchainPaths() const { return toolchain_; }
    void setToolchainPaths(const ToolchainPaths &paths) { toolchain_ = paths; }

    const PlayOptions &playOptions() const { return playOptions_; }
    void setPlayOptions(const PlayOptions &options) { playOptions_ = options; }

    // The editor's size on top of the display's own scale: 1.5 draws everything half as
    // large again (View > UI scale).
    float uiScale() const { return uiScale_; }
    void setUiScale(float scale) { uiScale_ = scale; }
    // The scale the panel layout (layout.ini, in pixels) was made at: another scale rebuilds it.
    float layoutScale() const { return layoutScale_; }
    void setLayoutScale(float scale) { layoutScale_ = scale; }
    // The version of the default layout the saved one was made from (EditorApp::LAYOUT_VERSION).
    int layoutVersion() const { return layoutVersion_; }
    void setLayoutVersion(int version) { layoutVersion_ = version; }

    // The scene the canvas shows beside a one-screen scene, for reference (CanvasAlongside):
    // per project folder and scene; "" for none. Editor-only: never in the game's files.
    std::string alongsideScene(const std::string &project, const std::string &scene) const;
    void setAlongsideScene(const std::string &project, const std::string &scene, const std::string &other);

private:
    std::string folder_;
    std::vector<KnownProject> projects_;
    std::vector<std::string> scanFolders_;
    std::vector<std::string> removedProjects_;
    bool startInProjectList_ = true;
    std::string codeEditor_;
    std::vector<EmulatorEntry> emulators_;
    bool needsDefaultEmulatorPaths_ = false;
    std::string playEmulator_;
    PlayTarget playTarget_ = PlayTarget::PcHost;
    std::map<std::string, std::string> dsiByProject_; // project folder -> MAC
    std::map<std::string, std::string> languageByProject_; // project folder -> preview language
    PlayOptions playOptions_;
    ToolchainPaths toolchain_;
    float uiScale_ = 1.1f;
    float layoutScale_ = 0;
    int layoutVersion_ = 0;
    std::map<std::string, std::map<std::string, std::string>> alongside_; // project -> scene -> scene beside
};

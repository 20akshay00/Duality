// EditorSettingsWindow: the per-user settings (EditorSettings), as Godot's Editor Settings beside
// Project Settings. Project Settings holds what the game is and goes into its git repository;
// this window holds what depends on the machine, such as where its programs are.
//
//   Paths   the code editor's command; the emulators Play can use, each named by the user, with
//           its program and arguments ({rom}: the ROM's path), added and removed here; the
//           toolchain's folders (toolchain_finder.h), each empty to be found automatically, and
//           the toolchain builds use, with why each place tried before it didn't work
//   Project list  whether the editor starts in it; the folders it scans for games (project_list.h),
//           added and removed here, and Rescan
//
// Changes are saved when a field is left (or on Enter), as in Project Settings. While a name is
// empty or taken, its problem shows and the list isn't saved.

#pragma once

#include "editor/app/editor_settings.h"

#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct SDL_Window;

class EditorSettingsWindow
{
public:
    enum class Tab
    {
        Paths,
        ProjectList
    };
    // The fields from the settings, and the window shown at `tab`.
    void open(const EditorSettings &settings, Tab tab = Tab::Paths);
    bool isOpen() const { return open_; }

    // Draws it while open. Changes go into `settings` and are saved at once. `toolchain` is what
    // the editor found; `engineFolder` is duality's folder (a space in it stops make).
    void draw(EditorSettings &settings, SDL_Window *window, const ToolchainReport &toolchain,
              const std::string &engineFolder);
    // True once after the toolchain's folders changed or Check again was pressed: the editor looks
    // for the toolchain again.
    bool takeToolchainChanged() { return std::exchange(toolchainChanged_, false); }
    // True once after a scan folder was added or removed, or Rescan pressed: the list scans again.
    bool takeScanFoldersChanged() { return std::exchange(scanFoldersChanged_, false); }

private:
    void drawPaths(EditorSettings &settings, SDL_Window *window, const ToolchainReport &toolchain,
                   const std::string &engineFolder);
    void drawEmulators(EditorSettings &settings, SDL_Window *window);
    void browse(size_t emulator, const std::string &start, SDL_Window *window);
    void drawToolchain(EditorSettings &settings, SDL_Window *window, const ToolchainReport &toolchain,
                       const std::string &engineFolder);
    void drawProjectList(EditorSettings &settings, SDL_Window *window);
    // `field`: a toolchain folder's index, or SCAN_FOLDER for a new scan folder.
    void browseFolder(int field, const std::string &start, SDL_Window *window);
    static constexpr int SCAN_FOLDER = -1;
    void saveToolchain(EditorSettings &settings);
    // The list as edited into the settings and saved, unless a name has a problem.
    void saveEmulators(EditorSettings &settings);

    bool open_ = false;
    std::string codeEditor_;              // the fields' text
    std::vector<EmulatorEntry> emulators_; // as edited
    std::vector<std::string> savedNames_;  // as saved, by row: a rename moves the Play target with it
    std::string nameProblem_;
    ToolchainPaths toolchain_; // as edited
    bool toolchainChanged_ = false;
    bool scanFoldersChanged_ = false;
    std::optional<Tab> selectTab_; // the tab open() asked for, selected on the next draw

    // The OS's file dialog answers on another thread; draw() takes the answer.
    std::mutex chosenMutex_;
    size_t asked_ = 0;                                     // the row whose Browse opened it; guarded
    std::optional<std::pair<size_t, std::string>> chosen_; // guarded by chosenMutex_
    int askedFolder_ = 0;                                   // the toolchain field whose Browse opened it
    std::optional<std::pair<int, std::string>> chosenFolder_; // guarded by chosenMutex_
};

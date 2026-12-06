// EditorSettingsWindow: the per-user settings (EditorSettings), as Godot's Editor Settings beside
// Project Settings. Project Settings holds what the game is and goes into its git repository;
// this window holds what depends on the machine, such as where its programs are.
//
//   Paths   the code editor's command; the emulators Play can use, each named by the user, with
//           its program and arguments ({rom}: the ROM's path), added and removed here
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
    void open(const EditorSettings &settings); // the fields from the settings, and the window shown
    bool isOpen() const { return open_; }

    // Draws it while open. Changes go into `settings` and are saved at once.
    void draw(EditorSettings &settings, SDL_Window *window);

private:
    void drawPaths(EditorSettings &settings, SDL_Window *window);
    void drawEmulators(EditorSettings &settings, SDL_Window *window);
    void browse(size_t emulator, const std::string &start, SDL_Window *window);
    // The list as edited into the settings and saved, unless a name has a problem.
    void saveEmulators(EditorSettings &settings);

    bool open_ = false;
    std::string codeEditor_;              // the fields' text
    std::vector<EmulatorEntry> emulators_; // as edited
    std::vector<std::string> savedNames_;  // as saved, by row: a rename moves the Play target with it
    std::string nameProblem_;

    // The OS's file dialog answers on another thread; draw() takes the answer.
    std::mutex chosenMutex_;
    size_t asked_ = 0;                                     // the row whose Browse opened it; guarded
    std::optional<std::pair<size_t, std::string>> chosen_; // guarded by chosenMutex_
};

// placeSideBySide: View > "Editor and code side by side" (docs/editor-plan.md, section 5.10).
// The editor takes the left part of the screen it is on (its work area: without the task
// bar), the code editor the right part.
//
// On Windows the code editor is VS Code's top-level window, the one whose title names the
// project's folder if several are open; elsewhere only the editor moves (the window manager
// owns other programs' windows), and the message says so.

#pragma once

#include <string>

struct SDL_Window;

// `folderName`: the project folder's name (VS Code's title shows it). Returns what it did,
// for the log; `ok` false if the code editor couldn't be placed.
std::string placeSideBySide(SDL_Window *editor, const std::string &folderName, bool &ok);

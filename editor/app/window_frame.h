// The window's frame, drawn by the system: on Windows a dark title bar to match the editor
// (Windows 10: the system's dark one; Windows 11: the identity's background and ink).
// Elsewhere it does nothing.

#pragma once

struct SDL_Window;

namespace window_frame {

// Call before the window is first shown (Windows 10 doesn't repaint the title bar until then).
void useDarkTitleBar(SDL_Window *window);

} // namespace window_frame

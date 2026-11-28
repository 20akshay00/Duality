#include "editor/app/window_frame.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <dwmapi.h>
#include <windows.h>
#endif

namespace window_frame {

void useDarkTitleBar(SDL_Window *window)
{
#ifdef _WIN32
    HWND hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd)
        return;
    // DWMWA_USE_IMMERSIVE_DARK_MODE: 20 since Windows 10 20H1, 19 before it.
    const BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark)))
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof dark);
    // Windows 11 (fails harmlessly on 10): DWMWA_CAPTION_COLOR, DWMWA_TEXT_COLOR as COLORREF
    // (0x00BBGGRR): the identity's background #131217 and ink #ebe8f1.
    const COLORREF caption = RGB(0x13, 0x12, 0x17), text = RGB(0xeb, 0xe8, 0xf1);
    DwmSetWindowAttribute(hwnd, 35, &caption, sizeof caption);
    DwmSetWindowAttribute(hwnd, 36, &text, sizeof text);
#else
    (void)window;
#endif
}

} // namespace window_frame

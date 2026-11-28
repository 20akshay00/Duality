#include "editor/app/side_by_side.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <vector>
#endif

namespace {

constexpr float EDITOR_SHARE = 0.55f; // the editor's part of the width; the scene view wants room

#ifdef _WIN32
struct CodeWindowSearch
{
    std::wstring folder;
    HWND best = nullptr, any = nullptr;
};

std::wstring wide(const std::string &s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

BOOL CALLBACK visit(HWND window, LPARAM data)
{
    auto *search = reinterpret_cast<CodeWindowSearch *>(data);
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr)
        return TRUE;
    wchar_t title[512];
    if (GetWindowTextW(window, title, 512) <= 0)
        return TRUE;
    const std::wstring t = title;
    if (t.find(L"Visual Studio Code") == std::wstring::npos)
        return TRUE;
    if (!search->any)
        search->any = window;
    if (!search->folder.empty() && t.find(search->folder) != std::wstring::npos && !search->best)
        search->best = window;
    return TRUE;
}

void place(HWND window, int x, int y, int w, int h)
{
    ShowWindow(window, SW_RESTORE); // a maximised window can't be moved
    SetWindowPos(window, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}
#endif

} // namespace

std::string placeSideBySide(SDL_Window *editor, const std::string &folderName, bool &ok)
{
    ok = false;
#ifdef _WIN32
    HWND self = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(editor), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!self)
        return "Side by side: no window handle";
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromWindow(self, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    const int w = work.right - work.left, h = work.bottom - work.top;
    const int split = int(float(w) * EDITOR_SHARE);

    CodeWindowSearch search{wide(folderName)};
    EnumWindows(visit, reinterpret_cast<LPARAM>(&search));
    HWND code = search.best ? search.best : search.any;
    place(self, work.left, work.top, split, h);
    if (!code)
        return "Side by side: VS Code isn't open (open a script, then try again); the editor took the left part";
    place(code, work.left + split, work.top, w - split, h);
    ok = true;
    return "Side by side: the editor on the left, VS Code on the right";
#else
    (void)folderName;
    SDL_Rect work{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(editor), &work))
        return std::string("Side by side: ") + SDL_GetError();
    SDL_RestoreWindow(editor);
    const int split = int(float(work.w) * EDITOR_SHARE);
    SDL_SetWindowPosition(editor, work.x, work.y);
    SDL_SetWindowSize(editor, split, work.h);
    return "Side by side: the editor took the left part; place the code editor on the right (only Windows moves it)";
#endif
}

#include "duality/pc_tools/monitor/monitor_window.h"

#include "duality/app.h"
#include "duality/core/assert.h"

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"

namespace {

constexpr int WIDTH = 620, HEIGHT = 760; // logical pixels, before the display's scale

} // namespace

void MonitorWindow::shutdown()
{
    if (!window_)
        return;
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    renderer_ = nullptr;
    open_ = false;
}

void MonitorWindow::create(SDL_Window *game)
{
    const float scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(game));
    const float s = scale > 0 ? scale : 1.0f;
    DL_ASSERT(SDL_CreateWindowAndRenderer("duality: resources", int(WIDTH * s), int(HEIGHT * s),
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN, &window_, &renderer_),
              "can't open the monitor's window: %s", SDL_GetError());

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; // no imgui.ini next to the game
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    fonts_ = monitor_style::apply(s);
    ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer3_Init(renderer_);
}

void MonitorWindow::toggle(SDL_Window *game)
{
    if (!window_)
        create(game);
    open_ = !open_;
    if (!open_)
    {
        SDL_HideWindow(window_);
        selection_ = {};
        return;
    }
    // Beside the game window, on its right.
    int x, y, w, h;
    SDL_GetWindowPosition(game, &x, &y);
    SDL_GetWindowSize(game, &w, &h);
    SDL_SetWindowPosition(window_, x + w + 12, y);
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0"); // the game keeps the keyboard
    SDL_ShowWindow(window_);
}

bool MonitorWindow::handleEvent(const SDL_Event &event)
{
    if (!window_)
        return false;
    const SDL_Window *from = SDL_GetWindowFromEvent(&event);
    if (from != window_)
        return false;
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
    {
        open_ = false;
        selection_ = {};
        SDL_HideWindow(window_);
        return true;
    }
    ImGui_ImplSDL3_ProcessEvent(&event);
    return true;
}

void MonitorWindow::frame(const DisplayEmulator &display, const DisplayState &state, uint32_t displayMicros)
{
    const uint64_t start = SDL_GetTicksNS();
    if (!recordingOwners_) // from the next build on
    {
        app::renderer().recordOwners(&owners_);
        app::renderer().recordQuads(&quadOwners_);
        app::stage().recordCallOwners({callOwners_, DL_GEOMETRY_CALLS});
        recordingOwners_ = true;
    }

    // A new root (a scene change, F5) starts new marks.
    const SceneStage &stage = app::stage();
    if (stage.tree(Engine::Main).root() != markedRoots_[0] || stage.tree(Engine::Sub).root() != markedRoots_[1])
    {
        marks_.reset();
        markedRoots_[0] = stage.tree(Engine::Main).root();
        markedRoots_[1] = stage.tree(Engine::Sub).root();
        selection_ = {};
        // "level1", or "level1 (top) · inventory (bottom)" with two one-screen scenes.
        sceneNames_.clear();
        for (int t = 0; t < ENGINE_COUNT; t++)
        {
            if (!stage.tree(Engine(t)).root())
                continue;
            const SceneData *scene = stage.tree(Engine(t)).currentScene();
            if (!sceneNames_.empty())
                sceneNames_ += "  \xC2\xB7  "; // a middle dot (UTF-8)
            sceneNames_ += scene ? scene->name : "(scene built in code)";
            if (stage.tree(Engine(t)).singleScreen())
                sceneNames_ += stage.screenOf(stage.tree(Engine(t))) == Screen::Top ? " (top)" : " (bottom)";
        }
    }
    collectCounters(display, state, snapshot_);
    marks_.record(snapshot_);
    const uint32_t host[HOST_STAGE_COUNT] = {displayMicros, monitorMicros_};
    history_.push(app::frameTimes(), host);

    if (open_)
    {
        collectDetails(display, state, owners_, quadOwners_, {callOwners_, DL_GEOMETRY_CALLS}, snapshot_);
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const MonitorPanelInput in{snapshot_, marks_, history_, fonts_,
                                   sceneNames_.empty() ? "(no scene)" : sceneNames_.c_str(), app::frameCount()};
        if (monitor_panels::draw(in, selection_))
            marks_.reset();
        ImGui::Render();
        const ImVec4 bg = ImGui::ColorConvertU32ToFloat4(monitor_style::PANEL);
        SDL_SetRenderDrawColorFloat(renderer_, bg.x, bg.y, bg.z, 1.0f);
        SDL_RenderClear(renderer_);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
        SDL_RenderPresent(renderer_);
    }
    monitorMicros_ = uint32_t((SDL_GetTicksNS() - start) / 1000);
}

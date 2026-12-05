#include "editor/canvas/model_preview.h"

#include "editor/canvas/canvas_textures.h"
#include "editor/canvas/preview_platform.h"
#include "editor/canvas/preview_scene.h"
#include "editor/canvas/viewport_3d.h"
#include "duality/platform/pc/monitor/monitor_style.h"

#include "imgui.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

ModelPreview::ModelPreview(SceneLoader load) : load_(std::move(load)) {}

ModelPreview::~ModelPreview() = default;

void ModelPreview::unload()
{
    if (scene_)
        scene_->unload();
    loaded_.clear();
    problems_.clear();
}

void ModelPreview::endFrame()
{
    if (!drawn_ && !loaded_.empty())
        unload();
    drawn_ = false;
}

void ModelPreview::draw(const std::string &sceneName, CanvasTextures &textures, float width)
{
    drawn_ = true;
    if (!scene_)
        scene_ = std::make_unique<PreviewScene>();
    if (loaded_ != sceneName)
    {
        unload();
        load_(*scene_, sceneName, problems_);
        loaded_ = sceneName;
        camera_.reset();
        camera_.pitch = -0.4f;
        Viewport3D::frame(camera_, *scene_, nullptr);
        startSeconds_ = ImGui::GetTime();
    }
    const int w = std::clamp(int(width), 64, 480), h = w * 3 / 4;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + float(w), at.y + float(h)}, monitor_style::SUNK);
    if (scene_->root())
    {
        // Half a turn every five seconds, from the front right.
        camera_.yaw = 0.6f + float(ImGui::GetTime() - startSeconds_) * 3.14159265f / 5.0f;
        const DisplayEmulator &emu = preview_platform::display();
        bool changed = false;
        try
        {
            changed = renderer_.render(*scene_->root(), camera_.viewPoint(w, h), w, h, emu.textureMemory().data(),
                                       emu.texturePalettes().data(), {}, 0);
        }
        catch (const EnginePanic &e)
        {
            if (problems_.empty())
                problems_.push_back(std::string("engine: ") + e.what());
        }
        if (SDL_Texture *t = textures.view3D(CanvasTextures::VIEW_3D_MODEL_PREVIEW, renderer_.pixels(), w, h, changed))
            draw->AddImage(ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))), at, {at.x + float(w), at.y + float(h)});
    }
    draw->AddRect(at, {at.x + float(w), at.y + float(h)}, monitor_style::FAINT);
    ImGui::Dummy({float(w), float(h)});
    for (const std::string &p : problems_)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::WARN), "%s", p.c_str());
}

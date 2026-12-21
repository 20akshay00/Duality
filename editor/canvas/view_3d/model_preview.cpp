#include "editor/canvas/view_3d/model_preview.h"

#include "editor/canvas/preview/animation_preview.h"
#include "editor/canvas/preview/canvas_textures.h"
#include "editor/canvas/preview/preview_platform.h"
#include "editor/canvas/preview/preview_scene.h"
#include "editor/canvas/view_3d/viewport_3d.h"
#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/pc_tools/monitor/monitor_style.h"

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

// The model's AnimationPlayer: the first in its scene (nullptr if it has none).
AnimationPlayer *ModelPreview::player() const
{
    if (!scene_ || !scene_->root())
        return nullptr;
    for (Node &n : scene_->root()->children())
        if (AnimationPlayer *p = n.as<AnimationPlayer>())
            return p;
    return nullptr;
}

void ModelPreview::animationChooser(float width)
{
    AnimationPlayer *p = player();
    if (!p)
        return;
    const std::vector<const AnimationData *> animations = animationsOf(p->library);
    if (animations.empty())
        return;
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo("##animation", animation_.empty() ? "(rest pose)" : animation_.c_str()))
    {
        if (ImGui::Selectable("(rest pose)", animation_.empty()))
        {
            animation_.clear();
            if (p->skeleton)
                p->skeleton->showRest();
            p->stop();
        }
        for (const AnimationData *a : animations)
        {
            const std::string name = animationShortName(*a);
            if (ImGui::Selectable(name.c_str(), name == animation_))
            {
                animation_ = name;
                try
                {
                    p->stop();
                    p->play(name.c_str(), 0);
                }
                catch (const EnginePanic &e)
                {
                    problems_.push_back(std::string("engine: ") + e.what());
                    animation_.clear();
                }
            }
        }
        ImGui::EndCombo();
    }
    // Played by the editor's clock; one that doesn't loop starts again from its end.
    if (!animation_.empty())
    {
        if (!p->isPlaying())
            p->play();
        p->advance(fx12::fromRaw(int32_t(std::lround(std::min(double(ImGui::GetIO().DeltaTime), 0.25) * 4096))));
        scene_->update();
    }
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
        animation_.clear();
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
    animationChooser(float(w));
    for (const std::string &p : problems_)
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(monitor_style::WARN), "%s", p.c_str());
}

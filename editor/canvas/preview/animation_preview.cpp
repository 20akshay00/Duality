#include "editor/canvas/preview/animation_preview.h"

#include "editor/canvas/preview/preview_scene.h"
#include "editor/canvas/preview/preview_platform.h"
#include "duality/nodes/3d/skeleton/animation_player.h"

#include <algorithm>
#include <cmath>

void AnimationPreview::play(const std::string &playerPath, const std::string &animation)
{
    path_ = playerPath;
    animation_ = animation;
    started_ = false;
}

void AnimationPreview::stop()
{
    if (path_.empty())
        return;
    path_.clear();
    animation_.clear();
    started_ = false;
    resetRequested_ = true;
}

bool AnimationPreview::playing(const std::string &playerPath, const std::string &animation) const
{
    return !path_.empty() && path_ == playerPath && animation_ == animation;
}

void AnimationPreview::sceneRebuilt()
{
    path_.clear();
    animation_.clear();
    started_ = false;
}

bool AnimationPreview::takeResetRequest()
{
    const bool asked = resetRequested_;
    resetRequested_ = false;
    return asked;
}

void AnimationPreview::step(PreviewScene &scene, double seconds)
{
    if (path_.empty())
        return;
    Node *node = scene.root() ? scene.find(path_) : nullptr;
    AnimationPlayer *player = node ? node->as<AnimationPlayer>() : nullptr;
    if (!player)
    {
        sceneRebuilt(); // the node went, or isn't a player any more
        return;
    }
    try
    {
        if (!started_)
        {
            player->play(animation_.c_str(), 0);
            started_ = true;
        }
        else if (player->isPlaying())
            player->advance(fx12::fromRaw(int32_t(std::lround(std::min(seconds, 0.25) * 4096))));
        scene.update();
    }
    catch (const EnginePanic &)
    {
        sceneRebuilt(); // no skeleton, an unknown name: the Inspector's warnings say why
    }
}

std::vector<const AnimationData *> animationsOf(const std::string &library)
{
    std::vector<const AnimationData *> out;
    if (library.empty())
        return out;
    const std::string prefix = library + "/";
    for (const AnimationEntry *e = AnimationEntry::first(); e; e = e->next())
        if (std::string(e->animation().name).rfind(prefix, 0) == 0)
            out.push_back(&e->animation());
    std::sort(out.begin(), out.end(),
              [](const AnimationData *a, const AnimationData *b) { return std::string(a->name) < b->name; });
    return out;
}

std::vector<std::string> keyframeAnimationsOf(const std::string &library)
{
    std::vector<std::string> out;
    if (library.empty())
        return out;
    const std::string prefix = library + "/";
    for (const KeyframeAnimationEntry *e = KeyframeAnimationEntry::first(); e; e = e->next())
        if (std::string(e->animation().name).rfind(prefix, 0) == 0)
            out.push_back(std::string(e->animation().name).substr(prefix.size()));
    std::sort(out.begin(), out.end());
    return out;
}

std::string animationShortName(const AnimationData &animation)
{
    const std::string name = animation.name;
    const size_t slash = name.rfind('/');
    return slash == std::string::npos ? name : name.substr(slash + 1);
}

std::vector<std::string> boneNamesOf(const std::string &skeleton)
{
    std::vector<std::string> out;
    if (const SkeletonData *s = skeleton.empty() ? nullptr : SkeletonData::find(skeleton.c_str()))
        for (int i = 0; i < s->boneCount; i++)
            out.push_back(s->boneNames[i]);
    return out;
}

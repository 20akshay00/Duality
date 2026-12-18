#include "editor/canvas/preview/keyframe_preview.h"

#include "editor/canvas/preview/preview_platform.h"
#include "editor/canvas/preview/preview_scene.h"
#include "duality/nodes/object/registry.h"

#include <string>

std::vector<bool> applyKeyframesAt(PreviewScene &scene, const std::string &playerPath,
                                   const KeyframeAnimation &animation, fx12 frame)
{
    std::vector<bool> applied(size_t(animation.trackCount), false);
    Node *player = scene.root() ? scene.find(playerPath) : nullptr;
    Node *base = player ? player->parent() : nullptr;
    if (!base)
        return applied;
    for (int i = 0; i < animation.trackCount; i++)
    {
        const KeyframeTrack &track = animation.tracks[i];
        const bool self = track.path[0] == '.' && track.path[1] == '\0';
        Node *node = self ? base : base->findNode(track.path);
        if (!node)
            continue;
        bool fits = false;
        for (const TypeInfo *t = &node->type(); t && !fits; t = t->base)
            fits = t->id == track.typeId;
        if (!fits)
            continue;
        if (track.kind == KeyframeTrackKind::Method)
        {
            applied[size_t(i)] = node->type().findMethod(track.memberId) != nullptr;
            continue;
        }
        const Property *p = node->type().findProperty(track.memberId);
        if (!p)
            continue;
        try
        {
            writePacked(*node, *p, track.sample(frame));
            applied[size_t(i)] = true;
        }
        catch (const EnginePanic &)
        {
            // A setter that refuses the value (out of its range): the track is marked, the rest go on.
        }
    }
    scene.update();
    return applied;
}

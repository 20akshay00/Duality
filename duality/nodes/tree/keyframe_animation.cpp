#include "duality/nodes/tree/keyframe_animation.h"

#include <cstring>

namespace {
constinit KeyframeAnimationEntry *animationList = nullptr;
} // namespace

PackedValue KeyframeTrack::sample(fx12 frame) const
{
    if (keyCount == 0)
        return {};
    // The last key at or before `frame` (tracks have a few keys: a straight search).
    int i = 0;
    while (i + 1 < keyCount && fx12(int(keys[i + 1].frame)) <= frame)
        i++;
    const Keyframe &k = keys[i];
    if (kind == KeyframeTrackKind::Step || i + 1 == keyCount || frame <= fx12(int(k.frame)))
        return k.value;
    const Keyframe &next = keys[i + 1];
    const fx12 t = (frame - fx12(int(k.frame))) / fx12(int(next.frame) - int(k.frame));
    return blendPacked(packed, k.value, next.value, easeValue(k.trans, k.ease, t));
}

const KeyframeAnimation *KeyframeAnimation::find(uint32_t id)
{
    for (const KeyframeAnimationEntry *e = animationList; e; e = e->next())
        if (e->animation().id == id)
            return &e->animation();
    return nullptr;
}

const KeyframeAnimation *KeyframeAnimation::find(const char *name)
{
    for (const KeyframeAnimationEntry *e = animationList; e; e = e->next())
        if (std::strcmp(e->animation().name, name) == 0)
            return &e->animation();
    return nullptr;
}

KeyframeAnimationEntry::KeyframeAnimationEntry(const KeyframeAnimation &animation)
    : animation_(&animation), next_(animationList)
{
    animationList = this;
}

KeyframeAnimationEntry::~KeyframeAnimationEntry()
{
    for (KeyframeAnimationEntry **link = &animationList; *link; link = &(*link)->next_)
        if (*link == this)
        {
            *link = next_;
            break;
        }
}

KeyframeAnimationEntry *KeyframeAnimationEntry::first() { return animationList; }

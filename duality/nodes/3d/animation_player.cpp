#include "duality/nodes/3d/animation_player.h"

#include "duality/core/assert.h"

#include <cstdio>
#include <cstring>

DL_TYPE(AnimationPlayer,
        DL_FIELD(skeleton),
        DL_FIELD(library),
        DL_FIELD(autoplay),
        DL_FIELD(speedScale),
        DL_SIGNAL(animationFinished));

const AnimationData &AnimationPlayer::find(const char *animation) const
{
    char full[96];
    std::snprintf(full, sizeof full, "%s/%s", library, animation);
    if (const AnimationData *found = AnimationData::find(full))
        return *found;
    char names[96] = "";
    const size_t prefix = std::strlen(library);
    for (const AnimationEntry *e = AnimationEntry::first(); e; e = e->next())
    {
        const char *n = e->animation().name;
        if (std::strncmp(n, library, prefix) == 0 && n[prefix] == '/' && std::strlen(names) + 24 < sizeof names)
        {
            std::strcat(names, names[0] ? ", " : "");
            std::strncat(names, n + prefix + 1, 20);
        }
    }
    DL_PANIC("'%s': model '%s' has no animation '%s' (it has: %s)", name(), library, animation,
             names[0] ? names : "none");
}

void AnimationPlayer::play(const char *animation)
{
    if (animation && *animation)
    {
        const AnimationData &a = find(animation);
        if (&a != animation_)
        {
            animation_ = &a;
            frame_ = 0;
        }
    }
    if (!animation_)
        return;
    if (!playing_ && !animation_->loop && frame_ >= animation_->length())
        frame_ = 0; // a finished one plays again from the start
    playing_ = true;
    DL_ASSERT(skeleton, "'%s': no skeleton to play on (set its `skeleton` path)", name());
    skeleton->showAnimation(*animation_, frame_);
}

void AnimationPlayer::stop()
{
    playing_ = false;
    frame_ = 0;
}

const char *AnimationPlayer::currentAnimation() const
{
    if (!animation_)
        return "";
    const char *slash = std::strrchr(animation_->name, '/');
    return slash ? slash + 1 : animation_->name;
}

fx12 AnimationPlayer::currentAnimationPosition() const
{
    return animation_ ? frame_ / animation_->fps : fx12(0);
}

void AnimationPlayer::engineProcess()
{
    if (!autoplayDone_)
    {
        autoplayDone_ = true;
        if (autoplay && *autoplay)
            play(autoplay);
    }
    if (!playing_ || !animation_)
        return;
    frame_ += fx12(animation_->fps) * speedScale / 60;
    const fx12 length = fx12(animation_->length());
    if (animation_->loop)
    {
        while (frame_ >= length)
            frame_ -= length;
    }
    else if (frame_ >= length)
    {
        frame_ = length;
        playing_ = false;
        skeleton->showAnimation(*animation_, frame_);
        animationFinished.emit(*this);
        return;
    }
    skeleton->showAnimation(*animation_, frame_);
}

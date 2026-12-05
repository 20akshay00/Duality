#include "duality/nodes/3d/animation_player.h"

#include "duality/core/assert.h"

#include <cstdio>
#include <cstring>

DL_TYPE(AnimationPlayer,
        DL_FIELD(skeleton),
        DL_FIELD(library),
        DL_FIELD(autoplay),
        DL_FIELD(speedScale),
        DL_FIELD(defaultBlendTime),
        DL_SIGNAL(animationStarted),
        DL_SIGNAL(animationFinished));

namespace {

// `frame` kept within `animation`: round again if it loops, held at its end if not.
fx12 wrapOrHold(const AnimationData &animation, fx12 frame)
{
    const fx12 length = fx12(animation.length());
    if (!animation.loop)
        return frame < length ? frame : length;
    while (frame >= length)
        frame -= length;
    return frame;
}

} // namespace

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

void AnimationPlayer::play(const char *animation, fx12 blendTime)
{
    bool started = false;
    if (animation && *animation)
    {
        const AnimationData &a = find(animation);
        if (&a != animation_)
        {
            const fx12 blend = blendTime < 0 ? defaultBlendTime : blendTime;
            if (blend > 0)
            {
                // Fade from what shows now: the animation (or the rest pose), or, mid-fade, the one
                // that weighs more.
                if (!fading_ || fadeDone_ * 2 >= fadeLength_)
                {
                    fadeFrom_ = animation_;
                    fadeFromFrame_ = frame_;
                }
                fading_ = true;
                fadeDone_ = 0;
                fadeLength_ = blend * a.fps;
            }
            else
                fading_ = false;
            animation_ = &a;
            frame_ = 0;
            started = true;
        }
    }
    if (!animation_)
        return;
    if (!playing_ && (stopped_ || (!animation_->loop && frame_ >= animation_->length())))
    {
        frame_ = 0; // a stopped or finished one plays again from the start
        started = true;
    }
    playing_ = true;
    stopped_ = false;
    show();
    if (started)
        animationStarted.emit(*this);
}

void AnimationPlayer::stop()
{
    playing_ = false;
    frame_ = 0;
    fading_ = false;
    stopped_ = true;
}

void AnimationPlayer::advance(fx12 seconds)
{
    if (animation_)
        advanceFrames(fx12(animation_->fps) * speedScale * seconds);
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

fx12 AnimationPlayer::currentAnimationLength() const
{
    return animation_ ? fx12(animation_->length()) / animation_->fps : fx12(0);
}

void AnimationPlayer::show()
{
    DL_ASSERT(skeleton, "'%s': no skeleton to play on (set its `skeleton` path)", name());
    if (fading_)
        skeleton->showBlend(fadeFrom_, fadeFromFrame_, *animation_, frame_, fadeDone_ / fadeLength_);
    else
        skeleton->showAnimation(*animation_, frame_);
}

void AnimationPlayer::advanceFrames(fx12 frames)
{
    if (fading_)
    {
        if (fadeFrom_)
            fadeFromFrame_ = wrapOrHold(*fadeFrom_, fadeFromFrame_ + frames * fadeFrom_->fps / animation_->fps);
        fadeDone_ += frames;
        if (fadeDone_ >= fadeLength_)
            fading_ = false;
    }
    frame_ += frames;
    if (!animation_->loop && frame_ >= fx12(animation_->length()))
    {
        frame_ = animation_->length();
        const bool wasPlaying = playing_;
        playing_ = false;
        show();
        if (wasPlaying)
            animationFinished.emit(*this);
        return;
    }
    frame_ = wrapOrHold(*animation_, frame_);
    show();
}

void AnimationPlayer::engineProcess()
{
    if (!autoplayDone_)
    {
        autoplayDone_ = true;
        if (autoplay && *autoplay)
            play(autoplay, 0);
    }
    if (playing_ && animation_)
        advanceFrames(fx12(animation_->fps) * speedScale / 60);
}

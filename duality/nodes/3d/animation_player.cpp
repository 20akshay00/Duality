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
        DL_FIELD(boneMask),
        DL_SIGNAL(animationStarted),
        DL_SIGNAL(animationFinished),
        DL_SIGNAL(markerReached));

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

void AnimationPlayer::start(const AnimationData &a, fx12 blendTime)
{
    const fx12 blend = blendTime < 0 ? defaultBlendTime : blendTime;
    if (blend > 0)
    {
        // Fade from what shows now: the animation (nullptr: what lies below), or, mid-fade, the one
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
    {
        fading_ = false;
        fadeFrom_ = nullptr;
    }
    animation_ = &a;
    frame_ = 0;
}

void AnimationPlayer::play(const char *animation, fx12 blendTime)
{
    queued_ = nullptr;
    bool started = false;
    if (animation && *animation)
    {
        const AnimationData &a = find(animation);
        if (&a != animation_)
        {
            start(a, blendTime);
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

void AnimationPlayer::playQueued()
{
    const AnimationData &next = *queued_;
    queued_ = nullptr;
    start(next, -1);
    playing_ = true;
    stopped_ = false;
    show();
    animationStarted.emit(*this);
}

void AnimationPlayer::queue(const char *animation)
{
    const AnimationData &a = find(animation);
    if (!playing_ || !animation_)
        play(animation);
    else
        queued_ = &a;
}

void AnimationPlayer::fadeOut(fx12 blendTime)
{
    queued_ = nullptr;
    if (!animation_)
        return;
    const fx12 blend = blendTime < 0 ? defaultBlendTime : blendTime;
    if (!fading_ || fadeDone_ * 2 >= fadeLength_)
    {
        fadeFrom_ = animation_;
        fadeFromFrame_ = frame_;
    }
    animation_ = nullptr;
    frame_ = 0;
    playing_ = false;
    stopped_ = false;
    fading_ = blend > 0 && fadeFrom_;
    if (fading_)
    {
        fadeDone_ = 0;
        fadeLength_ = blend * fadeFrom_->fps;
    }
    else
        fadeFrom_ = nullptr;
    show();
}

void AnimationPlayer::stop()
{
    playing_ = false;
    frame_ = 0;
    fading_ = false;
    fadeFrom_ = nullptr;
    stopped_ = true;
    queued_ = nullptr;
}

void AnimationPlayer::advance(fx12 seconds)
{
    if (const AnimationData *c = clock())
        advanceFrames(fx12(c->fps) * speedScale * seconds);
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

int AnimationPlayer::maskBone() const
{
    if (resolvedMask_ != boneMask) // found again when a script points `boneMask` elsewhere
    {
        resolvedMask_ = boneMask;
        maskBone_ = -1;
        if (boneMask && *boneMask)
        {
            maskBone_ = skeleton->findBone(boneMask);
            DL_ASSERT(maskBone_ >= 0, "'%s': its skeleton '%s' has no bone '%s' (boneMask)", name(),
                      skeleton->name(), boneMask);
        }
    }
    return maskBone_;
}

void AnimationPlayer::show()
{
    DL_ASSERT(skeleton, "'%s': no skeleton to play on (set its `skeleton` path)", name());
    const fx12 weight = fading_ ? fadeDone_ / fadeLength_ : fx12(1);
    const int mask = maskBone();
    if (mask < 0)
        skeleton->showBaseBlend(fadeFrom_, fadeFromFrame_, animation_, frame_, weight);
    else if (animation_ || fading_)
        skeleton->showMasked(*this, mask, fadeFrom_, fadeFromFrame_, animation_, frame_, weight);
    else
        skeleton->hideMasked(*this);
}

void AnimationPlayer::emitMarkers(const AnimationData &a, fx12 from, fx12 to, bool withEnd)
{
    for (int i = 0; i < a.markerCount && animation_ == &a; i++)
    {
        const fx12 at = a.markers[i].frame;
        if (at >= from && (at < to || (withEnd && at == to)))
            markerReached.emit(*this, a.markers[i].name);
    }
}

void AnimationPlayer::advanceFrames(fx12 frames)
{
    if (fading_)
    {
        if (fadeFrom_)
        {
            const fx12 step = animation_ ? frames * fadeFrom_->fps / animation_->fps : frames;
            fadeFromFrame_ = wrapOrHold(*fadeFrom_, fadeFromFrame_ + step);
        }
        fadeDone_ += frames;
        if (fadeDone_ >= fadeLength_)
        {
            fading_ = false;
            fadeFrom_ = nullptr;
        }
    }
    if (!animation_) // fading out
    {
        show();
        return;
    }
    const AnimationData &a = *animation_;
    const fx12 before = frame_;
    const fx12 length = fx12(a.length());
    frame_ += frames;
    if (!a.loop && frame_ >= length)
    {
        frame_ = length;
        const bool wasPlaying = playing_;
        playing_ = false;
        show();
        emitMarkers(a, before, length, before < length);
        if (wasPlaying && animation_ == &a)
        {
            animationFinished.emit(*this);
            if (animation_ == &a && !playing_ && queued_)
                playQueued();
        }
        return;
    }
    if (a.loop && frame_ >= length && queued_) // came round: the queued one instead
    {
        emitMarkers(a, before, length, false);
        if (animation_ == &a && queued_)
            playQueued();
        return;
    }
    const bool wrapped = frame_ >= length;
    frame_ = wrapOrHold(a, frame_);
    show();
    if (wrapped)
    {
        emitMarkers(a, before, length, false);
        emitMarkers(a, 0, frame_, false);
    }
    else
        emitMarkers(a, before, frame_, false);
}

void AnimationPlayer::engineProcess()
{
    if (!autoplayDone_)
    {
        autoplayDone_ = true;
        if (autoplay && *autoplay)
            play(autoplay, 0);
    }
    // A fade also runs on after a play-once animation ends (a held pose shorter than the blend), or it
    // would freeze part way; advancing an ended one only holds its last sample. Paused, it waits.
    const bool ended = animation_ && !animation_->loop && frame_ >= fx12(animation_->length());
    if ((playing_ && animation_) || (fading_ && (!animation_ || ended)))
        advanceFrames(fx12(clock()->fps) * speedScale / 60); // not advance(1/60): 1/60 s isn't exact in fx12
}

void AnimationPlayer::engineExitTree()
{
    if (skeleton)
        skeleton->hideMasked(*this); // the skeleton mustn't keep a player that left
}

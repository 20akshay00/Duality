#include "duality/nodes/3d/skeleton/animation_player.h"
#include "duality/nodes/tree/idle_frames.h"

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

const KeyframeAnimation *AnimationPlayer::findKeyframes(const char *animation) const
{
    char full[96];
    std::snprintf(full, sizeof full, "%s/%s", library, animation);
    return KeyframeAnimation::find(full);
}

const AnimationData &AnimationPlayer::find(const char *animation) const
{
    char full[96];
    std::snprintf(full, sizeof full, "%s/%s", library, animation);
    if (const AnimationData *found = AnimationData::find(full))
        return *found;
    char names[96] = "";
    const size_t prefix = std::strlen(library);
    auto add = [&](const char *n) {
        if (std::strncmp(n, library, prefix) == 0 && n[prefix] == '/' && std::strlen(names) + 24 < sizeof names)
        {
            std::strcat(names, names[0] ? ", " : "");
            std::strncat(names, n + prefix + 1, 20);
        }
    };
    for (const AnimationEntry *e = AnimationEntry::first(); e; e = e->next())
        add(e->animation().name);
    for (const KeyframeAnimationEntry *e = KeyframeAnimationEntry::first(); e; e = e->next())
        add(e->animation().name);
    DL_PANIC("'%s': library '%s' has no animation '%s' (it has: %s)", name(), library, animation,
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
    queuedKeyframes_ = nullptr;
    bool started = false;
    if (animation && *animation)
    {
        if (const KeyframeAnimation *k = findKeyframes(animation))
        {
            if (k != keyframes_)
            {
                keyframes_ = k;
                animation_ = nullptr;
                fading_ = false;
                fadeFrom_ = nullptr;
                frame_ = 0;
                started = true;
            }
        }
        else
        {
            const AnimationData &a = find(animation);
            if (&a != animation_)
            {
                keyframes_ = nullptr;
                start(a, blendTime);
                started = true;
            }
        }
    }
    if (!animation_ && !keyframes_)
        return;
    const int length = keyframes_ ? keyframes_->length : animation_->length();
    const bool loops = keyframes_ ? keyframes_->loop : animation_->loop;
    if (!playing_ && (stopped_ || (!loops && frame_ >= fx12(length))))
    {
        frame_ = 0; // a stopped or finished one plays again from the start
        started = true;
    }
    playing_ = true;
    stopped_ = false;
    show();
    if (started)
    {
        animationStarted.emit(*this);
        if (keyframes_ && frame_ == 0)
            callKeys(*keyframes_, 0, true, 0, true); // its keys at the start
    }
}

void AnimationPlayer::playQueued()
{
    if (queuedKeyframes_)
    {
        keyframes_ = queuedKeyframes_;
        queuedKeyframes_ = nullptr;
        animation_ = nullptr;
        frame_ = 0;
    }
    else
    {
        const AnimationData &next = *queued_;
        queued_ = nullptr;
        keyframes_ = nullptr;
        start(next, -1);
    }
    playing_ = true;
    stopped_ = false;
    show();
    animationStarted.emit(*this);
    if (keyframes_ && frame_ == 0)
        callKeys(*keyframes_, 0, true, 0, true);
}

void AnimationPlayer::queue(const char *animation)
{
    const KeyframeAnimation *k = findKeyframes(animation);
    const AnimationData *a = k ? nullptr : &find(animation);
    if (!playing_ || (!animation_ && !keyframes_))
        play(animation);
    else
    {
        queued_ = a;
        queuedKeyframes_ = k;
    }
}

void AnimationPlayer::fadeOut(fx12 blendTime)
{
    queued_ = nullptr;
    queuedKeyframes_ = nullptr;
    if (keyframes_) // nothing to blend: it stops where it is, with none
    {
        keyframes_ = nullptr;
        frame_ = 0;
        playing_ = false;
        stopped_ = false;
        return;
    }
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
    queuedKeyframes_ = nullptr;
}

void AnimationPlayer::advance(fx12 seconds)
{
    if (keyframes_)
        advanceKeyframes(fx12(60) * speedScale * seconds);
    else if (const AnimationData *c = clock())
        advanceFrames(fx12(c->fps) * speedScale * seconds);
}

const char *AnimationPlayer::currentAnimation() const
{
    const char *full = keyframes_ ? keyframes_->name : animation_ ? animation_->name : nullptr;
    if (!full)
        return "";
    const char *slash = std::strrchr(full, '/');
    return slash ? slash + 1 : full;
}

fx12 AnimationPlayer::currentAnimationPosition() const
{
    return keyframes_ ? frame_ / 60 : animation_ ? frame_ / animation_->fps : fx12(0);
}

fx12 AnimationPlayer::currentAnimationLength() const
{
    return keyframes_   ? fx12(keyframes_->length) / 60
           : animation_ ? fx12(animation_->length()) / animation_->fps
                        : fx12(0);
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
    if (keyframes_)
    {
        applyKeyframes();
        return;
    }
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
            if (animation_ == &a && !playing_ && (queued_ || queuedKeyframes_))
                playQueued();
        }
        return;
    }
    if (a.loop && frame_ >= length && (queued_ || queuedKeyframes_)) // came round: the queued one instead
    {
        emitMarkers(a, before, length, false);
        if (animation_ == &a && (queued_ || queuedKeyframes_))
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

Node &AnimationPlayer::trackNode(const KeyframeTrack &track) const
{
    Node *base = parent();
    DL_ASSERT(base, "'%s': a player of keyframe animations needs a parent (its tracks' paths start there)", name());
    Node *node = track.path[0] == '.' && track.path[1] == '\0' ? base : base->findNode(track.path);
    DL_ASSERT(node, "'%s': animation '%s' moves '%s', which isn't there (paths start at %s)", name(),
              keyframes_->name, track.path, base->name());
    for (const TypeInfo *t = &node->type(); t; t = t->base)
        if (t->id == track.typeId)
            return *node;
    const TypeInfo *wanted = registry::find(track.typeId);
    DL_PANIC("'%s': animation '%s' has a track for a %s at '%s', but it is a %s", name(), keyframes_->name,
             wanted ? wanted->name : "?", track.path, node->type().name);
}

void AnimationPlayer::applyKeyframes()
{
    const KeyframeAnimation &k = *keyframes_;
    for (int i = 0; i < k.trackCount; i++)
    {
        const KeyframeTrack &track = k.tracks[i];
        if (track.kind == KeyframeTrackKind::Method)
            continue;
        Node &node = trackNode(track);
        const Property *p = node.type().findProperty(track.memberId);
        DL_ASSERT(p, "'%s': animation '%s': %s has no such property", name(), k.name, track.path);
        writePacked(node, *p, track.sample(frame_));
    }
}

void AnimationPlayer::callKeys(const KeyframeAnimation &k, fx12 from, bool withFrom, fx12 to, bool withTo)
{
    for (int i = 0; i < k.trackCount && keyframes_ == &k; i++)
    {
        const KeyframeTrack &track = k.tracks[i];
        if (track.kind != KeyframeTrackKind::Method)
            continue;
        for (int j = 0; j < track.keyCount && keyframes_ == &k; j++)
        {
            const fx12 at = fx12(int(track.keys[j].frame));
            if (at < from || at > to || (at == from && !withFrom) || (at == to && !withTo))
                continue;
            Node &node = trackNode(track);
            const MethodInfo *m = node.type().findMethod(track.memberId);
            DL_ASSERT(m && m->call, "'%s': animation '%s': %s has no such method without arguments", name(), k.name,
                      track.path);
            m->call(node);
        }
    }
}

void AnimationPlayer::advanceKeyframes(fx12 frames)
{
    const KeyframeAnimation &k = *keyframes_;
    const fx12 before = frame_;
    const fx12 length = fx12(k.length);
    frame_ += frames;
    if (!k.loop && frame_ >= length)
    {
        frame_ = length;
        const bool wasPlaying = playing_;
        playing_ = false;
        applyKeyframes();
        callKeys(k, before, false, length, true);
        if (wasPlaying && keyframes_ == &k)
        {
            animationFinished.emit(*this);
            if (keyframes_ == &k && !playing_ && (queued_ || queuedKeyframes_))
                playQueued();
        }
        return;
    }
    if (k.loop && frame_ >= length && (queued_ || queuedKeyframes_)) // came round: the queued one instead
    {
        callKeys(k, before, false, length, false);
        if (keyframes_ == &k && (queued_ || queuedKeyframes_))
            playQueued();
        return;
    }
    const bool wrapped = frame_ >= length;
    while (frame_ >= length)
        frame_ -= length;
    applyKeyframes();
    if (wrapped)
    {
        callKeys(k, before, false, length, false); // a key at the length is the next round's start
        callKeys(k, 0, true, frame_, true);
    }
    else
        callKeys(k, before, false, frame_, true);
}

void AnimationPlayer::engineProcess()
{
    if (!autoplayDone_)
    {
        autoplayDone_ = true;
        if (autoplay && *autoplay)
            play(autoplay, 0);
    }
    if (keyframes_)
    {
        if (playing_)
        {
            advanceKeyframes(speedScale); // a frame a frame, at speed 1
            idle_frames::requestFrame();
        }
        return;
    }
    // A fade also runs on after a play-once animation ends (a held pose shorter than the blend), or it
    // would freeze part way; advancing an ended one only holds its last sample. Paused, it waits.
    const bool ended = animation_ && !animation_->loop && frame_ >= fx12(animation_->length());
    if ((playing_ && animation_) || (fading_ && (!animation_ || ended)))
    {
        advanceFrames(fx12(clock()->fps) * speedScale / 60); // not advance(1/60): 1/60 s isn't exact in fx12
        idle_frames::requestFrame(); // a pose every frame
    }
}

void AnimationPlayer::engineExitTree()
{
    if (skeleton)
        skeleton->hideMasked(*this); // the skeleton mustn't keep a player that left
}

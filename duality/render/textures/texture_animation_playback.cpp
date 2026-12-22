#include "duality/render/textures/texture_animation_playback.h"

#include "duality/core/assert.h"

#include <cstring>

void TextureAnimationPlayback::setAnimation(const char *name)
{
    if (!name)
        name = "";
    if (std::strcmp(name, animation_) == 0)
        return;
    animation_ = name;
    resolvedFor_ = nullptr; // found again at the next frame
    step_ = 0;
    elapsed_ = 0;
}

void TextureAnimationPlayback::rewindIfFinished(bool playing, bool loop)
{
    if (!playing && !loop && step_ == sequenceLength() - 1)
    {
        step_ = 0;
        elapsed_ = 0;
    }
}

void TextureAnimationPlayback::resolve(const Texture &t, const char *owner)
{
    resolvedFor_ = &t;
    if (animation_[0] == '\0')
    {
        if (t.animationCount() > 0)
            use(t.animation(0));
        else
            use(TextureAnimation{"", 0, uint16_t(t.frameCount()), AnimationDirection::Forward});
    }
    else
    {
        const TextureAnimation *a = t.findAnimation(animation_);
        if (!a)
        {
            char names[96] = "";
            for (int i = 0; i < t.animationCount() && std::strlen(names) + 24 < sizeof names; i++)
            {
                std::strcat(names, i ? ", " : "");
                std::strncat(names, t.animation(i).name, 20);
            }
            DL_PANIC("'%s': texture '%s' has no animation '%s' (it has: %s)", owner, t.name(), animation_,
                     names[0] ? names : "none");
        }
        use(*a);
    }
    if (step_ >= sequenceLength())
        step_ = 0;
}

void TextureAnimationPlayback::use(const TextureAnimation &a)
{
    first_ = a.first;
    count_ = a.count;
    direction_ = a.direction;
}

// Forward and reverse show each frame once; ping-pong goes there and back without
// repeating the end frames: 0 1 2 3 2 1 | 0 1 2 3 2 1 ...
int TextureAnimationPlayback::sequenceLength() const
{
    return direction_ == AnimationDirection::PingPong && count_ > 1 ? 2 * count_ - 2 : count_;
}

int TextureAnimationPlayback::frameAt(int step) const
{
    switch (direction_)
    {
    case AnimationDirection::Reverse:
        return first_ + count_ - 1 - step;
    case AnimationDirection::PingPong:
        return first_ + (step < count_ ? step : 2 * count_ - 2 - step);
    case AnimationDirection::Forward:
    default:
        return first_ + step;
    }
}

int TextureAnimationPlayback::advance(const Texture &t, bool playing, bool loop, fx12 speed, int frames,
                                      bool &finished, const char *owner)
{
    finished = false;
    if (resolvedFor_ != &t)
        resolve(t, owner);

    if (playing && speed > 0 && frames > 0)
    {
        elapsed_ += speed * frames;
        // Past the current frame's time: on to the next (several, if speed is high).
        while (elapsed_ >= fx12(t.frameTicks(frameAt(step_))))
        {
            elapsed_ -= fx12(t.frameTicks(frameAt(step_)));
            if (step_ + 1 < sequenceLength())
                step_++;
            else if (loop)
                step_ = 0;
            else
            {
                elapsed_ = 0; // stays on the last frame
                finished = true;
                break;
            }
        }
    }
    return frameAt(step_);
}

int TextureAnimationPlayback::framesToNextFrame(const Texture &t, fx12 speed) const
{
    const int32_t left = (fx12(t.frameTicks(frameAt(step_))) - elapsed_).raw();
    const int32_t perFrame = speed.raw();
    const int32_t frames = perFrame > 0 ? (left + perFrame - 1) / perFrame : 1;
    return frames < 1 ? 1 : int(frames);
}

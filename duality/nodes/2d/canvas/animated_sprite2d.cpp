#include "duality/nodes/2d/canvas/animated_sprite2d.h"

#include "duality/core/assert.h"

#include <cstring>

DL_TYPE(AnimatedSprite2D,
        DL_ACCESSOR(animation, animation, setAnimation),
        DL_FIELD(playing),
        DL_FIELD(loop),
        DL_FIELD(speed),
        DL_SIGNAL(finished));

void AnimatedSprite2D::setAnimation(const char *name)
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

void AnimatedSprite2D::play(const char *name)
{
    if (name)
        setAnimation(name);
    if (!playing && !loop && step_ == sequenceLength() - 1)
    {
        step_ = 0; // a finished one-shot animation plays again from the start
        elapsed_ = 0;
    }
    playing = true;
}

void AnimatedSprite2D::resolve()
{
    const Texture *t = texture();
    resolvedFor_ = t;
    if (animation_[0] == '\0')
    {
        if (t->animationCount() > 0)
            use(t->animation(0));
        else
            use(TextureAnimation{"", 0, uint16_t(t->frameCount()), AnimationDirection::Forward});
    }
    else
    {
        const TextureAnimation *a = t->findAnimation(animation_);
        if (!a)
        {
            char names[96] = "";
            for (int i = 0; i < t->animationCount() && std::strlen(names) + 24 < sizeof names; i++)
            {
                std::strcat(names, i ? ", " : "");
                std::strncat(names, t->animation(i).name, 20);
            }
            DL_PANIC("'%s': texture '%s' has no animation '%s' (it has: %s)", name(), t->name(), animation_,
                     names[0] ? names : "none");
        }
        use(*a);
    }
    if (step_ >= sequenceLength())
        step_ = 0;
}

void AnimatedSprite2D::use(const TextureAnimation &a)
{
    first_ = a.first;
    count_ = a.count;
    direction_ = a.direction;
}

// Forward and reverse show each frame once; ping-pong goes there and back without
// repeating the end frames: 0 1 2 3 2 1 | 0 1 2 3 2 1 ...
int AnimatedSprite2D::sequenceLength() const
{
    return direction_ == AnimationDirection::PingPong && count_ > 1 ? 2 * count_ - 2 : count_;
}

int AnimatedSprite2D::frameAt(int step) const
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

void AnimatedSprite2D::engineProcess()
{
    const Texture *t = texture();
    if (!t)
        return;
    if (resolvedFor_ != t)
        resolve();

    if (playing && speed > 0)
    {
        elapsed_ += speed;
        // Past the current frame's time: on to the next (several, if speed is high).
        while (elapsed_ >= fx12(t->frameTicks(frameAt(step_))))
        {
            elapsed_ -= fx12(t->frameTicks(frameAt(step_)));
            if (step_ + 1 < sequenceLength())
                step_++;
            else if (loop)
                step_ = 0;
            else
            {
                playing = false; // stays on the last frame
                elapsed_ = 0;
                frame = frameAt(step_);
                finished.emit(*this);
                return;
            }
        }
    }
    frame = frameAt(step_);
}

#include "duality/nodes/3d/sprites/animated_sprite3d.h"

DL_TYPE(AnimatedSprite3D,
        DL_ACCESSOR(animation, animation, setAnimation),
        DL_FIELD(playing),
        DL_FIELD(loop),
        DL_FIELD(speed),
        DL_SIGNAL(finished));

void AnimatedSprite3D::setAnimation(const char *name)
{
    playback_.setAnimation(name);
}

void AnimatedSprite3D::play(const char *name)
{
    if (name)
        setAnimation(name);
    playback_.rewindIfFinished(playing, loop); // a finished one-shot animation plays again from the start
    playing = true;
}

void AnimatedSprite3D::engineProcess()
{
    const Texture *t = texture();
    if (!t)
        return;
    bool ended = false;
    const bool running = playing && speed > 0;
    frame = playback_.advance(*t, playing, loop, speed, counted_.advance(running), ended, name());
    if (ended)
    {
        playing = false; // stays on the last frame
        finished.emit(*this);
    }
    else if (running)
        idle_frames::requestFrameIn(playback_.framesToNextFrame(*t, speed)); // the next picture's frame
}

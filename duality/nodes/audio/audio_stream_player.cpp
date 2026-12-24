#include "duality/nodes/audio/audio_stream_player.h"
#include "duality/nodes/tree/idle_frames.h"

#include "duality/nodes/tree/scene_tree.h"

DL_TYPE(AudioStreamPlayer,
        DL_ACCESSOR(stream, stream, setStream),
        DL_FIELD(volume),
        DL_FIELD(pitch),
        DL_FIELD(pan),
        DL_FIELD(autoplay),
        DL_FIELD(loop),
        DL_FIELD(jingle),
        DL_FIELD(fade),
        DL_SIGNAL(finished),
        DL_METHOD(play),
        DL_METHOD(stop));

AudioStreamPlayer::Kind AudioStreamPlayer::kind() const
{
    if (audio::isEffect(*stream_)) // a recording or a chip sound
        return Kind::Effect;
    return jingle ? Kind::Jingle : Kind::Music;
}

void AudioStreamPlayer::setStream(const SoundEntry *stream)
{
    if (stream == stream_)
        return;
    stop();
    stream_ = stream;
}

void AudioStreamPlayer::play()
{
    if (!stream_)
        return;
    switch (kind())
    {
    case Kind::Effect:
        effect_.start(*stream_, volume, pitch, pan); // (one at a time: it stops the one playing)
        break;
    case Kind::Music:
        audio::playMusic(*stream_, fade, loop, volume);
        audio::musicEnded(); // forget an earlier end of this song
        musicVolume_ = volume;
        break;
    case Kind::Jingle:
        audio::playJingle(*stream_, volume);
        audio::jingleEnded();
        break;
    }
    playing_ = true;
}

void AudioStreamPlayer::stop()
{
    if (!playing_ || !stream_)
        return;
    playing_ = false;
    switch (kind())
    {
    case Kind::Effect:
        effect_.stop();
        break;
    case Kind::Music:
        if (audio::music() == stream_) // still ours (another player may have changed the song)
            audio::stopMusic(fade);
        break;
    case Kind::Jingle:
        if (audio::jingle() == stream_)
            audio::stopJingle();
        break;
    }
}

void AudioStreamPlayer::engineEnterTree()
{
    if (autoplay && !tree()->editorMode()) // the editor's preview is silent
        play();
}

void AudioStreamPlayer::engineProcess()
{
    if (!playing_ || !stream_)
        return;
    bool ended = false;
    switch (kind())
    {
    case Kind::Effect:
        ended = !effect_.follow(volume, pan);
        if (!ended) // audio::frame() counts idle frames too (audio::update runs in them)
            idle_frames::requestFrameIn(effect_.framesLeft());
        break;
    case Kind::Music:
        if (audio::musicEnded() == stream_)
            ended = true;
        else if (audio::music() != stream_)
            playing_ = false; // replaced by another song: stopped, not finished
        else if (volume != musicVolume_)
        {
            audio::playMusic(*stream_, fade, loop, volume); // the song it plays already: its new volume
            musicVolume_ = volume;
        }
        break;
    case Kind::Jingle:
        if (audio::jingleEnded() == stream_)
            ended = true;
        else if (audio::jingle() != stream_)
            playing_ = false;
        break;
    }
    if (ended)
    {
        playing_ = false;
        finished.emit(*this);
    }
}

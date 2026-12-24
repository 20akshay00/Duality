#include "duality/nodes/audio/audio_stream_player3d.h"

#include "duality/nodes/3d/camera3d.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(AudioStreamPlayer3D,
        DL_ACCESSOR(stream, stream, setStream),
        DL_FIELD(volume),
        DL_FIELD(pitch),
        DL_FIELD(maxDistance),
        DL_FIELD(autoplay),
        DL_SIGNAL(finished),
        DL_METHOD(play),
        DL_METHOD(stop));

AudioStreamPlayer3D::Levels AudioStreamPlayer3D::levels() const
{
    const Camera3D *camera = Camera3D::currentIn(*tree()->root());
    if (!camera)
        return {0, 0};
    const Transform3D &ears = camera->globalTransform();
    const Vector3 toSound = globalTransform().origin - ears.origin;
    const fx12 distance = toSound.length();
    if (distance >= maxDistance)
        return {0, 0}; // (and the dot product below stays in range)
    // Closer than a metre the pan eases to the middle, or a sound passing through the camera would jump
    // from one speaker to the other.
    const fx12 right = toSound.dot(ears.basis.x.normalized());
    return {volume * (1 - distance / maxDistance), std::clamp(right / std::max(distance, fx12(1)), fx12(-1), fx12(1))};
}

void AudioStreamPlayer3D::setStream(const SoundEntry *stream)
{
    if (stream == stream_)
        return;
    stop();
    stream_ = stream;
}

void AudioStreamPlayer3D::play()
{
    if (!stream_ || !isInsideTree())
        return;
    playing_ = true;
    start();
    idle_frames::requestFrame();
}

void AudioStreamPlayer3D::start()
{
    DL_ASSERT(audio::isEffect(*stream_), "'%s': '%s' is music, which has no place in the world; use an AudioStreamPlayer",
              name(), stream_->name);
    waiting_ = false;
    const Levels l = levels();
    effect_.start(*stream_, l.volume, pitch, l.pan);
}

void AudioStreamPlayer3D::stop()
{
    effect_.stop();
    playing_ = waiting_ = false;
}

void AudioStreamPlayer3D::engineEnterTree()
{
    Node3D::engineEnterTree();
    if (autoplay && stream_ && !tree()->editorMode()) // the editor's preview is silent
    {
        playing_ = waiting_ = true; // the camera may enter the tree after this node
        idle_frames::requestFrame();
    }
}

void AudioStreamPlayer3D::engineExitTree()
{
    stop();
    Node3D::engineExitTree();
}

void AudioStreamPlayer3D::engineProcess()
{
    Node3D::engineProcess();
    if (!playing_)
        return;
    if (waiting_)
    {
        start();
        idle_frames::requestFrame();
        return;
    }
    const Levels l = levels();
    if (effect_.follow(l.volume, l.pan))
    {
        idle_frames::requestFrameIn(effect_.framesLeft());
        return;
    }
    playing_ = false;
    finished.emit(*this);
}

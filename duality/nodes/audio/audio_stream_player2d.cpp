#include "duality/nodes/audio/audio_stream_player2d.h"

#include "duality/nodes/2d/canvas/camera2d.h"
#include "duality/nodes/2d/on_screen/screen_place.h"
#include "duality/nodes/tree/idle_frames.h"
#include "duality/nodes/tree/scene_tree.h"

#include <algorithm>

DL_TYPE(AudioStreamPlayer2D,
        DL_ACCESSOR(stream, stream, setStream),
        DL_FIELD(volume),
        DL_FIELD(pitch),
        DL_FIELD(maxDistance),
        DL_FIELD(autoplay),
        DL_SIGNAL(finished),
        DL_METHOD(play),
        DL_METHOD(stop));

AudioStreamPlayer2D::Levels AudioStreamPlayer2D::levels() const
{
    const ScreenLayout layout = tree()->viewLayout();
    const Vector2 half{fx12(layout.width) / 2, fx12(layout.height) / 2};
    const Vector2 fromMiddle = screenPlaceOf(*this, *tree(), layout).pixels - half;
    const fx12 distance = fromMiddle.length();
    return {distance < maxDistance ? volume * (1 - distance / maxDistance) : fx12(0),
            std::clamp(fromMiddle.x / half.x, fx12(-1), fx12(1))};
}

bool AudioStreamPlayer2D::viewKnown() const
{
    if (underCanvasLayer(*this))
        return true;
    for (Engine e : {Engine::Main, Engine::Sub})
        if (const Camera2D *camera = tree()->cameraFor(e); camera && !camera->placed())
            return false;
    return true;
}

void AudioStreamPlayer2D::setStream(const SoundEntry *stream)
{
    if (stream == stream_)
        return;
    stop();
    stream_ = stream;
}

void AudioStreamPlayer2D::play()
{
    if (!stream_ || !isInsideTree())
        return;
    effect_.stop();
    playing_ = true;
    waiting_ = !viewKnown();
    if (!waiting_)
        start();
    idle_frames::requestFrame();
}

void AudioStreamPlayer2D::start()
{
    DL_ASSERT(audio::isEffect(*stream_), "'%s': '%s' is music, which has no place in the world; use an AudioStreamPlayer",
              name(), stream_->name);
    waiting_ = false;
    const Levels l = levels();
    effect_.start(*stream_, l.volume, pitch, l.pan);
}

void AudioStreamPlayer2D::stop()
{
    effect_.stop();
    playing_ = waiting_ = false;
}

void AudioStreamPlayer2D::engineEnterTree()
{
    Node2D::engineEnterTree();
    if (autoplay && stream_ && !tree()->editorMode()) // the editor's preview is silent
    {
        playing_ = waiting_ = true; // the camera may enter the tree after this node
        idle_frames::requestFrame();
    }
}

void AudioStreamPlayer2D::engineExitTree()
{
    stop();
    Node2D::engineExitTree();
}

void AudioStreamPlayer2D::engineProcess()
{
    Node2D::engineProcess();
    if (!playing_)
        return;
    if (waiting_)
    {
        if (viewKnown())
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

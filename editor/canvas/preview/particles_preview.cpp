#include "editor/canvas/preview/particles_preview.h"

#include "duality/nodes/2d/particles/particles2d.h"
#include "editor/canvas/preview/preview_scene.h"

#include <algorithm>

namespace {
constexpr int REST_FRAMES = 30;    // half a second between a one-shot's runs
constexpr int MAX_STEPS = 15;      // a slow editor frame catches up at most this many game frames
} // namespace

void ParticlesPreview::play(const std::string &path)
{
    path_ = path;
    started_ = false;
    owed_ = 0;
}

void ParticlesPreview::stop()
{
    if (path_.empty())
        return;
    path_.clear();
    resetRequested_ = true;
}

bool ParticlesPreview::takeResetRequest()
{
    const bool asked = resetRequested_;
    resetRequested_ = false;
    return asked;
}

void ParticlesPreview::step(PreviewScene &scene, double seconds)
{
    if (path_.empty())
        return;
    Node *node = scene.root() ? scene.find(path_) : nullptr;
    Particles2D *particles = node ? node->as<Particles2D>() : nullptr;
    if (!particles)
    {
        stop(); // the node went, or isn't a Particles2D any more
        return;
    }
    if (!started_)
    {
        particles->emitting = true; // as the game turns it on (a coin's burst is off until collected)
        restFrames_ = 0;
        started_ = true;
    }
    owed_ = std::min(owed_ + seconds, double(MAX_STEPS) / 60);
    for (; owed_ >= 1.0 / 60; owed_ -= 1.0 / 60)
    {
        if (!particles->emitting && particles->aliveCount() == 0 && ++restFrames_ >= REST_FRAMES)
        {
            particles->emitting = true; // a one-shot again
            restFrames_ = 0;
        }
        particles->advance();
    }
    scene.update();
}

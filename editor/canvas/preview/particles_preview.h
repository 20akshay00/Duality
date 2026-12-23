// ParticlesPreview: a Particles2D played in the canvas, from the Inspector's Play button (F5).
//
// The preview tree runs no process(), so particles are never born there; while a preview plays, the
// editor advances that one node a frame per 1/60 s of its own clock (Particles2D::advance). It plays
// as if emitting, and a one-shot fires again a moment after its last particle dies. Unlike an
// animation preview it survives the preview tree being rebuilt, so a value changed in the Inspector
// shows at once (the rebuilt node starts empty). Stop asks for a rebuild, so the node shows as the
// scene has it. Nothing is saved.

#pragma once

#include <string>

class PreviewScene;

class ParticlesPreview
{
public:
    // Plays the Particles2D at `path` (from the scene's root).
    void play(const std::string &path);
    // Ends the preview; the scene is rebuilt (takeResetRequest).
    void stop();
    bool playing(const std::string &path) const { return !path_.empty() && path == path_; }
    bool active() const { return !path_.empty(); } // particles shown (the editor keeps drawing)

    // Once a frame, before the canvas draws: the node moves on by `seconds`.
    void step(PreviewScene &scene, double seconds);
    // The preview tree was rebuilt: the node is new and empty, and starts again.
    void sceneRebuilt() { started_ = false; }
    // Whether the app should rebuild the preview tree now (after stop()); asks once.
    bool takeResetRequest();

private:
    std::string path_; // empty: no preview
    bool started_ = false;
    double owed_ = 0;   // seconds not yet stepped
    int restFrames_ = 0; // a one-shot's pause before it fires again
    bool resetRequested_ = false;
};

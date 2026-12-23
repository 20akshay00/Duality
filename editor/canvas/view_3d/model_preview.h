// ModelPreview: a model shown turning in the Inspector when its file is selected in the FileSystem
// panel (3D-13, docs/learning/3d.html section 5l), drawn as the DS draws it (view_3d_renderer.h) at the
// Inspector's width, framed whole, half a turn every five seconds.
//
// The model's scene (the one a scene instances: models/NAME.glb -> "NAME") is loaded into a
// PreviewScene of its own, on the sub engine, beside the canvas's: its meshes and textures come from
// ProjectAssets like every scene's, and its textures share the 3D texture memory with the open
// scene's while it is shown. It is unloaded as soon as a frame doesn't draw it (endFrame), and
// before the assets reload (unload).
//
// A model with animations (3D-14) gets a list under the picture: the chosen one plays by the
// editor's clock.

#pragma once

#include "editor/canvas/view_3d/orbit_camera.h"
#include "editor/canvas/view_3d/view_3d_renderer.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class AnimationPlayer;
class CanvasTextures;
class PreviewScene;

class ModelPreview
{
public:
    // Loads a scene by name into the given PreviewScene (on the sub engine); problems go to the vector.
    using SceneLoader = std::function<void(PreviewScene &, const std::string &sceneName, std::vector<std::string> &)>;

    explicit ModelPreview(SceneLoader load);
    ~ModelPreview();

    // Draws the model whose scene is `sceneName` at the cursor, `width` pixels wide (4:3).
    void draw(const std::string &sceneName, CanvasTextures &textures, float width);
    // Once a frame, after the panels: unloads the scene if nothing drew it.
    void endFrame();
    void unload();
    // A model is shown, turning (after endFrame: it was drawn this frame).
    bool shown() const { return !loaded_.empty(); }

private:
    AnimationPlayer *player() const;
    // Under the picture: the model's animations to play (models without any show nothing).
    void animationChooser(float width);

    SceneLoader load_;
    std::string animation_; // the one playing ("" for the rest pose)
    std::unique_ptr<PreviewScene> scene_;
    std::string loaded_; // the scene in scene_ ("" for none)
    std::vector<std::string> problems_;
    OrbitCamera camera_;
    View3DRenderer renderer_;
    double startSeconds_ = 0;
    bool drawn_ = false;
};

// AnimationPreview: an AnimationPlayer's animation played in the canvas, from the Inspector's Play
// button (3D-14 part 2, docs/learning/3d.html section 5m).
//
// The preview tree runs no process(), so nothing animates by itself; while a preview plays, the
// editor advances that one player by its own clock each frame (AnimationPlayer::advance) and
// re-places the nodes (PreviewScene::update). Nothing is saved. Any change to the scene rebuilds the
// preview tree, which ends the preview (sceneRebuilt); Stop asks for a rebuild, so the model goes
// back to how the scene shows it.

#pragma once

#include <string>
#include <vector>

struct AnimationData;
class PreviewScene;

class AnimationPreview
{
public:
    // Plays `animation` (its name in Blender) on the player at `playerPath` (from the scene's root).
    void play(const std::string &playerPath, const std::string &animation);
    // Ends the preview; the scene is rebuilt (takeResetRequest).
    void stop();
    // Whether that player is previewing that animation (still advancing, or held at the end of one
    // that doesn't loop).
    bool playing(const std::string &playerPath, const std::string &animation) const;
    bool active() const { return !path_.empty(); } // an animation shown (the editor keeps drawing)

    // Once a frame, before the canvas draws: the player moves on by `seconds`.
    void step(PreviewScene &scene, double seconds);
    // The preview tree was rebuilt: its player is gone, the preview ends.
    void sceneRebuilt();
    // Whether the app should rebuild the preview tree now (after stop()); asks once.
    bool takeResetRequest();

private:
    std::string path_, animation_; // path_ empty: no preview
    bool started_ = false;         // play() was called on the tree's player
    bool resetRequested_ = false;
};

// The animations converted for a model ("walker"), as AnimationPlayer::library names it, by name.
std::vector<const AnimationData *> animationsOf(const std::string &library);
// The keyframe animations of a library ("intro" for animations/intro.anim.json), by name without it, sorted.
std::vector<std::string> keyframeAnimationsOf(const std::string &library);
// An animation's name without its model ("walker/Walk" -> "Walk").
std::string animationShortName(const AnimationData &animation);
// A skeleton's bone names (SkeletonData, as Skeleton3D::bones names it); empty if unknown.
std::vector<std::string> boneNamesOf(const std::string &skeleton);

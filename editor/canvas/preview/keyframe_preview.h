// Keyframe previews: a keyframe animation's values at one moment, written onto the preview tree's
// nodes, for the Animation panel's scrubbing and playing (site/internals/gameplay-helpers.md, "Keyframe animations").
//
// It does what AnimationPlayer does each frame, minus the method keys (the preview runs no game code),
// but forgives what the player panics on: a track whose node, type or property doesn't fit the scene is
// skipped, and named in the result so the panel can mark it. The scene file is never touched; the app
// rebuilds the preview tree to show the scene as it is again.

#pragma once

#include "duality/nodes/tree/keyframe_animation.h"

#include <string>
#include <vector>

class PreviewScene;

// Writes `animation`'s value and step tracks at `frame` (fractions blend) onto the nodes under the
// player at `playerPath` (from the scene's root), its parent being where track paths start. Returns
// for each track whether it applied (method tracks: whether their node fits). Nothing applies if the
// player isn't in the tree.
std::vector<bool> applyKeyframesAt(PreviewScene &scene, const std::string &playerPath,
                                   const KeyframeAnimation &animation, fx12 frame);

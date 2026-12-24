// Pausing (docs/engine-pieces-plan.md, E1; design: site/internals/frame.md, "Pausing"): whether each node
// runs this frame. Three things stop the pausable nodes: the pause (SceneStage::setPaused), a hit-stop
// (freezeFor) and slow motion (setSlowMotion), which runs them on one frame in n.
//
// One state for the whole game, as idle_frames.h: tweens and coroutines come from pools both screens
// share. The loop calls beginFrame() once per VBlank; a request made during a frame counts from the next
// one, so within a frame every node sees the same answer whatever its place in the tree.
//
// What a game sees of it is the Pausing page (scene_stage.h).
//
// A pass that moves things outside engineProcess() must ask runs(node) itself.

#pragma once

#include "duality/nodes/object/node.h"

#include <cstdint>

namespace pausing {

// The requests: SceneStage passes the game's on (its comments say what each does).
void setPaused(bool paused);
bool paused(); // as last set; the nodes follow from the next frame
void freezeFor(int frames);
int frozenFrames(); // left of the hit-stop
void setSlowMotion(int everyNthFrame);
int slowMotion();

// The loop, once per VBlank (idle frames too): after input::update(), before idle_frames::beginFrame(),
// which must see the frames asked for here.
void beginFrame();

// This frame: bit `int(mode)` set for each mode that runs. Inherit's bit is never set: resolve it first.
uint32_t runningModes();
bool runs(const Node &node);
// A tween owned by no node counts as Pausable.
bool runsWithoutOwner();
// Whether a control answers the stylus and buttons: a hit-stop and slow motion don't stop it, or a tap on
// a skipped frame would be lost.
bool takesInput(const Node &node);

// While it lives, input:: answers as `node` should see it: a pausable node also gets what was pressed on
// the frames it was held. Outside one, input is the console's own.
class InputOf
{
public:
    explicit InputOf(const Node *node); // nullptr: a tween with no owner
    ~InputOf();
    InputOf(const InputOf &) = delete;
    InputOf &operator=(const InputOf &) = delete;

private:
    bool heldOver_;
};

void reset(); // (tests, the PC host's restart) running, full speed

} // namespace pausing

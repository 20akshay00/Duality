# nodes/gui

The GUI node types, a reduced form of Godot's Control family. A Control is a box that takes the focus
and touches; most controls draw nothing themselves, and their children (Labels, Sprite2Ds) are their
look. The input side lives in `nodes/servers/gui_input.h`, the GUI pass that runs at the start of each
frame, before `process()`. Walkthrough: docs/learning/transitions.html, section 9.

## Parts

- `control.h` (start here): the box, `focusMode`, focus neighbours, the "Focus" child shown while
  focused. Its header comment describes the whole GUI pass.
- Pressed things: `Button`, then `TextureButton` (its states are frames of one texture).
- Values: `Range` (abstract) -> `Slider` (abstract, moves a child named "Grabber") -> `HSlider`,
  `VSlider`; `TextureProgressBar` (fill levels are frames the art converter cuts).
- Drawn panels: `NinePatchRect` (one hardware sprite per piece), `Keyboard` (one generated image on
  an image layer; docs/learning/keyboard.html).
- `ScreenAnchor2D`: follows where a 2D or 3D node shows on screen (speech bubbles, name tags).
- `containers/`: `Container` (layout on demand) -> box, grid and `ScrollContainer` (F3 in
  docs/game-features-plan.md).

## Invariants

- A Control's `size` is a box centred on its global position, in world pixels; Node2D scale and
  rotation don't apply to it.
- Layout runs only when something changed (entering the tree, a child added or removed,
  `queueSort()`), at the next propagation and before the children take their transforms. Keep it off
  the per-frame path, so the editor's preview lays out the same as the game.
- A ScrollContainer hides an item that doesn't fit whole, because the DS's windows clip a screen area
  and can't follow a node's shape. A hidden item stays reachable by the d-pad, and focusing it
  scrolls it into view.
- Hidden controls take no touches or focus; leaving the tree drops the focus without `focusExited`.
- Input is muted during a transition's "out", so the GUI is too.

# GUI and input

Input is sampled once a frame into a snapshot, so every node that asks during one frame gets the same
answer. Buttons are reached through named actions, the stylus is a position plus the gestures
recognized from it, and the microphone is a button and a level. The GUI is a small family of
`Control` nodes, driven by the GUI pass at the start of each frame, before `process()`. The guide
[Menus and touch](../guides/menus-and-touch.md) shows how a game builds menus and reads gestures.

## Actions

An action is a name for a set of buttons, and a game asks about it like a
button: `input::pressed("jump")`. The name is hashed at compile time. An action is held while any of
its buttons is down, pressed on the frame the first goes down, and released on the frame the last
goes up. The built-in actions `ui_accept`, `ui_cancel` and `ui_up` to `ui_right` drive the GUI. A
game adds or rebinds actions in `input.json`, which dlscene compiles in, and `input::bind` remaps one
at run time. Asking for an action nobody defined panics with its name. Touch is not an action. It
stays a position.

The microphone is a button too. `Mic` is held while the level stays above a threshold, so an action
such as `"blow": ["Mic", "X"]` also works for a player without a microphone. `input::micLevel()`
gives the loudness from 0 to 1. The [sound](sound.md) page covers recording.

## Players

In a game on several consoles, `input::player(n)` gives one player's actions and stylus
(`duality/core/input/player_input.h`). Every console runs every player's script, so a script must be
able to ask about a player whose buttons are on another console; `input::held` and the rest stay this
console's own. What travels is one bit per action, in the action table's order, so each player keeps
their own button bindings. Consoles whose tables hold different actions don't find each other.

## Gestures

`input::gestures()` gives what the stylus did this frame: a tap, a double tap, a long press, a drag
with its movement since the last frame and its offset from where it began, or a flick with its speed.
The recognizer (`core/input/gesture_recognizer.h`) is plain state fed one touch a frame by
`input::update`, so gameplay code without a control can use it, and tests feed it lists of touches.
A touch stays a press until the stylus moves farther than a dead zone from where it began, or stays
still for the long-press time. The dead zone is measured from the touch's start, so jitter around a
still stylus never starts a drag. The flick speed comes from the last 4 frames before the release.
The thresholds come from input.json's `"gestures"` object and can change at run time.

Every tap fires at once on release, and the second tap of a pair also sets `doubleTap`. Making a
single tap wait out the double-tap window was rejected because every tap would arrive 0.3 s late. A
game that wants the two to exclude each other checks for itself.

## Controls

A `Control` (`nodes/gui/control.h`) is a box centred on its global position, in world pixels, that
takes the focus and touches. It draws nothing itself. Its children, such as Labels and sprites, are
its look, and a child named "Focus" is shown only while the control has the focus. `Button`,
`TextureButton`, `HSlider`, `VSlider`, `TextureProgressBar`, `NinePatchRect` and `Keyboard` build on
it. `ScreenAnchor2D` follows where a 2D or 3D node shows on the screen, for speech bubbles and name
tags.

Containers (`nodes/gui/containers/`) lay out their children: boxes, grids and `ScrollContainer`.
Layout runs only when something changed (entering the tree, a child added or removed, a call to
`queueSort()`), at the next propagation and before the children take their transforms, so the
editor's preview lays out the same as the game.

## The GUI pass

`GuiInput` (`nodes/servers/gui_input.h`) runs before `process()` in each tree:

- A tap goes to the topmost control under the stylus, the last one in tree order, because it is
  drawn last. That control gets `touched`, and the focus if its `focusMode` allows. Lifting the
  stylus tells it whether the stylus was still inside, which is when a `Button` is pressed.
- The d-pad moves the focus to the hand-set neighbour if there is one, else to the nearest
  control in that direction, measured between box centres.
- `ui_accept` goes to the focused control.
- Gestures go to the control the touch began on, every frame something happens, also while a
  drag is outside its box. A release reaches it before it is told the stylus lifted, so a tap
  arrives ahead of a Button's press.

Hidden controls take no touches or focus. Input is muted during a transition's "out" half, so the
GUI is too, and the gesture recognizer forgets the touch in progress so no flick fires as a scene
leaves.

## Scrolling lists

A `ScrollContainer` shows part of a list too long for its box. Its first child, a `VBoxContainer` or
a `GridContainer`, holds the items, and each item is ordinary nodes with their own look. An item that
does not fit the box whole is hidden, together with everything under it. A hidden item is still
reachable by the d-pad, and focusing it scrolls the list just enough to show it, with a glide.

A drag that starts on an item goes to the nearest container above that can scroll along the drag's
direction, unless the item uses drags itself, like a slider. The item is released, so a Button is not
pressed. The list follows the stylus, and a flick coasts, slowing by 1/16 a frame. With `pageSnap`
the list rests on whole pages.

Hiding whole items was chosen over clipping to the pixel. A hardware window clips a screen area, so
every other Label and sprite outside the box on that screen would vanish too, and transitions take
both windows while they run.

## Focus scopes

A menu opened over another, such as a command window over a party window, is a **focus scope**: any
control with `focusScope` on. Showing it opens the scope, and hiding or freeing it closes the scope.
The GUI pass keeps the open scopes on a stack of 8. While one is open, the d-pad, hand-set neighbours
and taps reach only controls inside the top one, and the windows below stay drawn. Each scope
remembers its opener, the control that had the focus when it opened, and closing gives the focus back
to it, so B returns to the exact entry. `ui_cancel` emits the top scope's `cancelled` and, with
`closeOnCancel` on, hides it.

`Control::propagate` notices a scope's change of visibility and reports it, and the next GUI pass
applies the reports first, because opening and closing emit focus signals and propagation is no
place for game code. Closes go first, from the top of the stack down, so two windows hidden in one
frame end on the first opener.

Visibility opens and closes a scope, and calls to open or close one were rejected. Scene files and
scripts only toggle `visible`, and a hidden scope cannot be left open, trapping the focus. Focus
scopes and the pushdown state machines are separate and joined by convention: a menu state's enter
shows its window, and its exit hides it.

## Controls while paused

A control takes the stylus and the buttons only if its `processMode` lets it run ([Pausing](frame.md#pausing)).
A control that had the focus when the game paused keeps it and hears nothing. The d-pad still moves on from
it to the menu's controls, and a menu that is a focus scope takes the focus as it opens. An open scope
that is paused, such as a command window under the pause menu, keeps its place in the stack and bounds
nothing until the pause ends.

## Menu views

The title screen, pause menu, options and save slots are templates a game copies in (`templates/menus/`),
as the dialogue views are. The guide [Title screens, pause menus and save slots](../guides/menus.md)
shows how a game uses them. The title screen and the pause menu each hold the options menu as an instance,
hidden. Labels are drawn in front of every sprite, so a view hides its own page while the options cover it,
and focuses the Options button again when they close.

Start is part of `ui_accept`, and it is also the pause menu's default button. The GUI pass runs before
`process()`, so a Start press on Resume closes the menu before the menu's own `process()` reads the same
press. The menu remembers that one of its buttons answered, or it would pause again at once.

The views report to the game through signals, and the game loads and saves. The save slots view can't
know the game's `DL_SAVE` struct, so `slotShown` hands the game each used slot's Label to write.

## Folders

- `duality/core/input/`: the snapshot, actions, gestures, the microphone's level, input scripts
- `duality/nodes/gui/`: `Control` and the controls; `containers/`: boxes, grids, `ScrollContainer`
- `duality/nodes/servers/gui_input.*`: the GUI pass, focus and scopes
- `duality/platform/nds/platform.cpp`, `platform/pc/platform.cpp`: `pollInput` on each platform
- `templates/menus/`: the menu views a game copies in

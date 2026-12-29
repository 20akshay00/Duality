# Gameplay helpers

These helpers spread a game's logic over time: timers, coroutines, keyframe animations, state
machines, paths and 2D particles. They count whole frames, because the engine runs one fixed step a
frame, and none of them allocates on the heap. Tweens are covered on the [frame](frame.md) page. The
guide [Timing and animation](../guides/timing.md) shows how a game uses them.

## Timer

`Timer` (`nodes/tree/timer.h`) emits `timeout` after `waitTime` seconds, once with `oneShot` or
repeating. `start()` converts `waitTime` into whole frames, rounded to the nearest and at least one,
so a 1-second timer fires on exactly the 60th frame. A repeat reads `waitTime` again, so a handler can
change the next wait. `timeout` is emitted after the restart, so a handler may stop the timer. A timer
that leaves the tree keeps its count and resumes when it enters again. `waitTime` is capped at 3600 s,
where `waitTime * 60` still fits in `fx12`.

## Coroutines

A node's member function that returns `Coroutine` (`nodes/object/coroutine.h`) can `co_await` a
signal, another coroutine, `waitFrames(n)`, `waitSeconds(s)` or `waitUntil(condition)`. The
engine builds them on C++20's coroutines.

- The compiler stores a coroutine's locals and its resume point in a frame, which comes from a pool
  of `DL_COROUTINES` (8) slots of `DL_COROUTINE_FRAME_BYTES` (256). A frame that is too big, or one
  too many, panics with the size needed. The showcase's largest measured 88 bytes on the DS.
- The promise's constructor receives the function's arguments with `*this` first, so a member
  coroutine knows its node. A node leaving the tree destroys its coroutines where they wait, as its
  tweens stop. A coroutine that removes its own node is destroyed at its next `co_await` or its end,
  never while it runs.
- A signal wait is a one-shot connection. Its handler disconnects itself, stores the signal's values
  and resumes the coroutine inside the emit. A coroutine whose awaited signal is destroyed never
  resumes and ends with its node.
- `coroutines::update()` checks the frame waits after the tweens. `waitFrames(n)` resumes `n` frames
  later, whether it was made in `process()` or in another pass.

## Keyframe animations

A keyframe animation changes node properties and calls methods on a timeline. It lives in its own
file, `animations/NAME.anim.json`, so scenes share it, and dlscene converts it into data
(`nodes/tree/keyframe_animation.h`). `AnimationPlayer` plays it, the same player that plays a
model's skeletal animations, with the same `play`, `queue`, `pause`, `stop` and signals.

A track names its node by a path from the player's parent, the node's type and one member. Naming
the type lets the converter check every value against the registry without knowing which scene plays
the file. Values blend from key to key along the earlier key's transition and easing, packed as tweens
pack theirs (`nodes/object/packed_value.h`). A method track calls a registered method without
arguments, so a sound is a `play` key on an `AudioStreamPlayer`. Times are whole frames.

Each frame the player finds every track's node by its path and the property by its ID, then writes it
through its setter. Keeping pointers to the nodes was rejected because a node freed or replaced
during the animation would be written through a stale pointer. The cost is a path walk and a property
search per track per frame, about 19 µs a property track in melonDS.

## State machines

A script declares an enum of states at file scope in its header and a member
`StateMachine<Class, Enum> brain;`. Each state's code is in methods named after it: for a state
`Chase`, `chaseEnter()`, `chaseProcess()` and `chaseExit()`, each optional. dlscript finds the
methods and writes the table, so nothing is listed by hand. The build reports a near-miss with the
name it expected, such as `ChaseEnter`, `chaseUpdate`, or a method with arguments.

`change()`, `push()` and `pop()` queue up to 4 changes. `brain.process(*this)` applies the queue,
runs the current state's process, and applies what that queued. With a depth as the third template
argument the machine is a pushdown machine: a push enters the new state without exiting the one
below, and a pop exits the top without entering the one below again. The table is static data in the
ROM, and the machine holds only its stack, queue and counters. As a property, the machine is its
enum, so a scene file and the Inspector set the starting state.

The owner chose a helper that the script owns. A node per state was rejected because it costs a node
per state per enemy. One method per state taking an event, as in Quake or Source, was rejected because
it has no enum, so the scene file, the Inspector and save data would have no names for the states. A
table written by hand was the first version and proved tedious.

## Paths

`Path2D` and `Path3D` hold a chain of cubic Bezier segments with handles, optionally
closed into a loop. A `PathFollow2D` or `PathFollow3D` child places itself `progress` units along the
curve and can turn to face along it. Followers are placed in the propagation pass, so a script or
tween that moves `progress` moves the follower in the same frame.

`EvenlySpacedCurve` (`core/math/geometry/evenly_spaced_curve.h`) walks each segment in small steps,
measures the polyline, and places up to 128 points at equal distances on it. A follower's place is
then one division and a blend of two neighbours. Equal steps in the curve's parameter were rejected
because a follower would move faster where the handles are far apart. The DS samples the curve, the
first time a path is used after a change and when it enters the tree, so scripts can build paths. A
path stores at most 31 points in 2D and 21 in 3D, inside the node. Sampling a four-segment oval takes
1.7 ms and the worst case 34 ms, so a long path built in the middle of play stalls the game. Following
costs 4 µs a follower a frame.

## 2D particles

`Particles2D` (`nodes/2d/particles/`) is a `Sprite2D` drawn once per living particle. The renderer
adds one sprite per particle at its offset from the node, with no turning or scaling.
`ParticleEmitter2D` keeps up to 64 particles in an array inside the node and moves them in
`engineProcess`. Emission runs in cycles one `lifetime` long, and `oneShot` runs one
cycle and emits `finished` after the last particle dies.

The texture's frames carry the look over a particle's life. With `frameRate` 0, a particle plays the
frames once from birth to death, so a strip that shrinks makes particles that shrink. Scale, rotation
and alpha per particle were rejected because they would use the screen's 32 matrices or bitmap
sprites. Each particle is one of the screen's 128 sprites. Moving 64 particles takes 92 µs a frame in
melonDS, and drawing them adds about 1.15 ms.

## What is on the screen

A `VisibleOnScreenNotifier2D` (`nodes/2d/on_screen/`) sends a signal when its box comes into view and
when it leaves. `SceneTree` keeps a list of those in the tree and checks each once a frame, after the
cameras have moved and before the frees, so a bullet freed by `screenExited` is gone the same frame. The
views of the two screens are worked out once for the whole list. A handler may remove any notifier, so
the tree remembers which one it checks next and moves on if that one leaves.

It is a node of its own because a signal takes 12 bytes on the DS. Two signals on `Node2D` would have
added 24 bytes to every sprite and label, whether a game used them or not.

## Folders

- `duality/nodes/tree/`: `Timer`, tweens, `keyframe_animation.h`
- `duality/nodes/object/coroutine.h`, `packed_value.h`: coroutines and packed values
- `duality/nodes/3d/skeleton/animation_player.h`: the player for both kinds of animation
- `duality/core/state_machine.h`: `StateMachine`; `asset_pipeline/source_code/script_scanner.cpp` finds the state methods
- `duality/nodes/2d/paths/`, `nodes/3d/paths/`, `core/math/geometry/evenly_spaced_curve.h`: paths
- `duality/nodes/2d/particles/`: `Particles2D` and its emitter
- `duality/nodes/2d/on_screen/`: `VisibleOnScreenNotifier2D`, and where a node shows (`screen_place.h`)
- `duality/asset_pipeline/scenes/keyframe_converter.*`: animation files into data

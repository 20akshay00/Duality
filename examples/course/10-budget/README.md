# Course chapter 10: Time and memory

The example for [Time and memory](../../../site/onboarding/budget.md). One screen of text and falling
balls. The balls come from a `ScenePool` of 24 slots (the Budget node's `capacity`), taken from scene
memory when the scene loads; each ball falls for about a second and frees its slot at the bottom.

Build and run: `run` in this folder (melonDS), `run pc`, or open the project in the editor.

What to try:

- A drops one ball. The screen shows the balls in use against the pool's size, the scene memory in
  use and the pool's share of it.
- Hold B to pour a ball every frame. More than 24 are soon falling at once, and the game stops with
  "ScenePool 'ball' is full: 24 of 24 instances in use (raise its capacity, or queueFree instances
  sooner)".
- X makes every ball do 400 fx12 divisions a frame. Drop balls one at a time and watch
  `process()`'s share of the frame grow until frames repeat.
- Once a second the game times 1000 fx12 multiplications and 1000 divisions with
  `platform::ticks()`. Compare melonDS, DSi mode and the PC host (`run pc`), where the cycles are the
  PC's time and say nothing about the DS. The scene memory line differs too, because the PC's
  pointers are 8 bytes.

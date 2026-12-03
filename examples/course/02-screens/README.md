# Course chapter 2: two screens

The example for [Two screens, two 2D engines](../../../site/onboarding/screens.md). Two one-screen
(Single) scenes run side by side: the stage, a box turning in 3D, on the top screen, drawn by the
main engine; the panel, with a Swap button, on the bottom screen, drawn by the sub engine. Each
says which engine draws it, which screen that engine drives, and how long the scene has run.

Build and run: `run` in this folder (melonDS), or open the project in the editor.

What to try:

- Tap **Swap screens**, or press A. The stage and its 3D move to the bottom screen and the panel
  to the top: one hardware bit changed, and each scene stays on its engine. Both clocks keep
  counting, because neither scene was loaded again.
- Press A to swap back: the button is on the top screen now, out of the stylus's reach.
- Open `project.json` in the editor's Project settings: the start scene and **Other screen** set
  which scene starts where, and the screen plan gives the main engine's BG0 to 3D.

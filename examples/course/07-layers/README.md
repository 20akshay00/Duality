# Course chapter 7: Layering, transparency and windows

The example for [Layering, transparency and windows](../../../site/onboarding/layers.md). The top
screen is a garden: the ground, a tree trunk and a river are one picture on the Back layer, the
tree's crown another on the Front layer, and the sprites (a walker, a ghost, five coins) sit between
the two by their `zIndex`. A ScreenWindow on the walker is a lantern for the night. The bottom
screen counts what the top screen's compositing costs.

Build and run: `run` in this folder (melonDS), or open the project in the editor. The art is made by
`make_art.py` (`py make_art.py`); its results are committed.

What to try:

- Walk with the D-pad. The walker goes under the crown and over the trunk, and it stays over the
  trunk when it walks up behind it: the trunk is part of the Back layer, and a layer has one
  priority. A game would make the trunk a sprite, sorted with the walker by their feet.
- Press B. The ghost turns see-through, and the coins it passes over vanish instead of showing
  through, because a see-through sprite blends with the layer under it, never with another sprite.
- Press A. A tween takes the ScreenEnvironment's `fade` to -12 over 40 frames; inside the walker's
  `Ellipse` window the fade is off, so a light follows the walker. A again brings the day back.
- Watch the river. A WaveEffect shifts only its lines (164 to 191), every frame.
- Press Y to put lanterns on the ground, each a lamp sprite with a ScreenWindow of its own. The first
  lights up; the second stays dark, because the screen's two shaped windows are taken (the walker's
  and the first lantern's), and the bottom screen counts it as left out. A third press takes both
  away again.

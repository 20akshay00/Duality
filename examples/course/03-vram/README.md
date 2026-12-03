# Course chapter 3: VRAM

The example for [VRAM](../../../site/onboarding/vram.md). The top screen is one scene for each of
duality's four built-in VRAM recipes ("2D", "3D", "3DBigTextures", "3DAllVram"), each using what its
recipe leaves the main engine. The bottom screen reports what the recipe in force gives each engine
and the 3D engine, read from the engine (`screen_plan::vram()`).

Build and run: `run` in this folder (melonDS), or open the project in the editor.

What to try:

- Press Right and Left to step through the recipes. A scene brings its recipe with it, so every
  step maps the nine banks anew. Watch the main engine's numbers on the bottom screen fall as the
  3D engine's texture memory grows, while the sub engine keeps everything until "3DAllVram".
- With "3DAllVram" the top screen has no text: the main engine has 16 KB of background memory
  left and Labels need 48 KB.
- The bottom screen is written in debug text, not Labels, for the same reason: with "3DAllVram"
  it has 32 KB.
- Open `scenes/vram_3d.scene.json`, set `"BG2"` in its `"screenPlan"` to `"Image Sky"` and build.
  The build stops, because the "3D" recipe leaves the top screen no extended background palettes,
  which Image layers need. Put it back to `"Off"` afterwards.

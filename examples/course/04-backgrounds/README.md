# Course chapter 4: backgrounds and tile maps

The example for [Backgrounds and tile maps](../../../site/onboarding/backgrounds.md). Both screens
use the standard screen plan: debug text on BG0, Labels on BG1, and two image layers, Front (BG2)
and Back (BG3), sharing one pool of 1023 tiles per screen.

- The top screen shows a tile map made in Tiled (`maps/track.tmj`, 128 x 12 tiles of 16 pixels:
  2048 x 192 pixels) on the Front layer, over a sky on the Back layer. Left and Right move the
  camera along it.
- The bottom screen shows a dial on the Front layer, turning for ever, over a picture on the Back
  layer in which no two 8x8 tiles are alike. Up and Down scale the dial.
- Each screen prints how many distinct 8x8 tiles each layer needs and how full its pool is.

Build and run: `run` in this folder (melonDS), or open the project in the editor. The art is made
by `make_art.py` (`py make_art.py`; the results are committed).

What to try:

- Scroll the map. It is 6144 cells of 8x8 pixels, and they need 23 distinct tiles, because a 16x16
  tile is four 8x8 ones and the map repeats its eight tiles. The sky's 768 cells need 39. Top
  screen: 62 of 1023.
- The bottom screen's picture needs a tile for every cell, 768, and the dial 48 (its mirrored
  quarters share tiles): 816 of 1023. A second picture like this one wouldn't fit.
- Scale the dial up and down while it turns. The layer's matrix changes each frame; nothing in
  video memory is written.
- Run it on the PC host (`run pc`) and press F4: the resource monitor shows each screen's
  "Background image tiles".
- Copy `art/backgrounds/plasma.png` to `plasma2.png`, give the bottom screen's Dial
  `"texture": "backgrounds/plasma2"`, build and run. The screen now needs 768 + 768 tiles, and the
  game stops with "image tiles full (bottom screen)" and the counts. (It has to be a second image:
  the same image twice on one screen is stored once.)

# Course chapter 5: Sprites

The example for [Sprites](../../../site/onboarding/sprites.md). The top screen is a comb, up to 144
sprites side by side on the same lines. Each sprite is drawn whole but shows only a 2-pixel bar at
its edge, and sprite *i*'s bar is at x = 2*i*, so the bars count the sprites the hardware actually
drew. The marks under the comb count in sixteens. The bottom screen shows how many sprites there
are, how many of the 128 sprite table entries and 32 rotation settings were used, and what the Game
Boy Advance's documented line budget would predict.

Build and run: `run` in this folder (melonDS), or open the project in the editor.

What to try:

- Press Up to add 16 sprites at a time. Past 128 the comb stops at the right edge, however many you
  add, and the bottom screen counts the ones left out: duality never writes more than the hardware's
  128 entries.
- Press A to make the sprites wider (8, 16, 32, 64 pixels). They show the same 2-pixel bar, but on
  real hardware a wide sprite costs more drawing time per line, so the comb gets shorter: sprites
  past the line's budget simply aren't drawn on those lines.
- Press B to mirror them. In duality a mirrored sprite takes a rotation setting (all of them share
  one), and the hardware draws a rotated sprite in a box twice as wide at twice the cost, so the comb
  gets much shorter still.
- Right and Left add or remove one sprite, to find the exact count where the comb stops growing.

The line budget only shows on a DS, DSi or 3DS. The PC host draws every sprite in the table, and
emulators may too. GBATEK documents only the Game Boy Advance's budget (1210 cycles a line; a sprite
costs its width in cycles, a rotated one 10 + 2 x its doubled width), which the bottom screen uses
for its prediction.

## Measured (to fill in)

The count where the comb stops, on a DSi, for each width:

| Width | Plain | Mirrored |
|---|---|---|
| 8 | | |
| 16 | | |
| 32 | | |
| 64 | | |

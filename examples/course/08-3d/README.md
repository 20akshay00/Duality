# Course chapter 8: 3D

The example for [3D](../../../site/onboarding/3d.md). The top screen shows 3D: a ball turning on the 3D
layer (BG0), a Label over it, and in front of it a band of quads stacked over the same lines, drawn
with raw 3D commands (`source/quad_stack.h`). The bottom screen shows what the 3D hardware reports
about the load, read with `platform::threeDLoad()` (`source/load_report.h`).

Build and run: `run` in this folder (melonDS), or open the project in the editor. The project uses the
"3D" VRAM recipe and gives BG0 to 3D in its screen plan.

What to try:

- Hold Up to add quads to the band, 4 a frame, and Down to take them away; R and L add and take 256
  at a time. Every quad covers the whole band, so each line of the band has as many polygons as the
  stack has quads, though you only see the newest.
- Watch "lines ahead", the fewest lines the 3D engine's 48-line cache had ready during the last
  frame (0-46). It falls as the band grows. "Late frames" counts frames in which a line wasn't ready
  when the screen needed it.
- Right and Left make the band wider or narrower (16 to 256 pixels), A makes it taller (16, 48, 96 or
  192 lines).
- Past about 2000 quads the ball loses polygons and then disappears, because duality sends your own
  commands first and the scene's meshes after them, and the hardware keeps only 2048 polygons a
  frame. "Frames over 2048" counts them.

On the PC host the 3D engine's timing isn't modelled: "lines ahead" shows `--`, no line is ever late,
and "busiest line" shows the most polygons on one line instead.

## The measurement

How much 3D work one line can take isn't documented. Run the example on a DSi (and a DS or 3DS if you
have one), and for each band size find the smallest stack that makes a late frame appear, and what
the late lines look like. The chapter and its demonstration (`site/_static/widgets/line-cache.js`,
`data-polygon-cycles` and `data-pixel-cycles`) take the result.

| Console | Width (px) | Height (lines) | Quads when "lines ahead" first reaches 0 | Quads at the first late frame | What a late line looks like |
|---|---|---|---|---|---|
| DSi | 256 | 48 | | | |
| DSi | 256 | 192 | | | |
| DSi | 64 | 48 | | | |
| DSi | 64 | 192 | | | |
| DSi | 16 | 192 | | | |

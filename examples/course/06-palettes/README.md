# Course chapter 6: Colour and palettes

The example for [Colour and palettes](../../../site/onboarding/colour.md). The top screen shows one
16-colour creature, drawn once, four ways: as drawn, in a red team's tint, in a blue team's tint
(two creatures each), and as a second copy of the image whose belly cycles. The bottom screen counts
the top screen's 16 palettes for 16-colour sprites: how many are in use, how many of those are
tinted copies, and how many tinted sprites were drawn untinted because none was free.

Build and run: `run` in this folder (melonDS), or open the project in the editor. The art is made by
`make_art.py` (`py make_art.py`); its results are committed.

What to try:

- Look at the counts first. Four palettes are in use: the creature, its cycling copy (the same
  colours, but a cycle makes it a different palette) and one tinted copy for each team, shared by
  both of its creatures.
- Press A. Red1 darkens and comes back through a tween, while Red2 stays as it is: during the tween
  Red1's tint differs from Red2's, so it has a copy of its own, and the count goes up by one.
- Press Up to add creatures in tints of their own, one at a time. Each takes a palette, so after
  twelve the screen's 16 are gone and the next ones come out in the image's own green. The bottom
  screen counts them. Down takes them away again, and the untinted ones get their tints back as
  palettes come free.
- The belly of the right-hand creature turns its three colours round eight times a second,
  without any pixel being redrawn (`art/creature_glow.import.json`).

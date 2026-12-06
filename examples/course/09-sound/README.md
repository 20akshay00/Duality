# Course chapter 9: Sound

The example for [Sound](../../../site/onboarding/sound.md). One screen of text; an
AudioStreamPlayer starts the music, an 8-channel tracker module (`sounds/music/dark.xm`, 7 KB). The
game has chip sounds, so 4 of the 16 channels are locked for them, and with the song playing 4 are
left for effects. Where the sounds come from: `sounds/README.md`.

Build and run: `run` in this folder (melonDS), `run pc`, or open the project in the editor.

What to try:

- A plays an effect with `audio::play`. B and X play chip sounds, a square wave
  (`sounds/ui/select.sfx.json`) and noise (`sounds/ui/hit.sfx.json`); open either in the editor's
  Inspector and change it by ear.
- Y plays a burst of ten effects, one every 3 frames, each a little higher. Only four channels are
  free: the first four take them, and from the fifth on each new effect takes the lowest-numbered
  effect's channel, so the second, third and fourth ring out and the later ones cut each other short.
- R plays a low effect through the `Steady` AudioStreamPlayer. Press it, then Y: the burst can't
  take its channel, so it plays to its end.
- Select swaps the music for `sounds/music/hub.ogg`, a 25-second recording that the build streams
  from the ROM's files (`build/nitrofs/sounds/music/hub.dls`, 810 KB), and back. Both fade over the
  player's 30 frames.
- Blow on the microphone (PC host: hold M over the window) and watch its level.

# Course chapter 11: Input and saves

The example for [Input and saves](../../../site/onboarding/input.md). The top screen shows what is
saved and what the input reads; the bottom screen holds a `Keyboard`. Everything shown is kept in one
`DL_SAVE` struct (`CourseSave` in `source/input_save.h`), loaded once when the scene starts.

Build and run: `run` in this folder (melonDS), `run pc`, or open the project in the editor. In
melonDS, saving needs an SD card image (Config > Emu settings > DLDI: enable it and pick an image
file); without one the top screen says "No SD card: nothing is saved" and the game runs anyway.

What to try:

- Type a name on the keyboard, with the stylus or with the d-pad and A, and press Start. The name is
  stored, and the top screen shows the store's result and how long it took.
- R stores too. Select moves the `save` action to Y (and back), with `input::bind`. The binding is
  part of the save, so after a restart Y still saves.
- Touch the bottom screen outside the keyboard and drag. The top screen shows the stylus in
  bottom-screen pixels and how far it moved since it touched down.
- Close the lid (F3 in the PC host). The game stores in `onLidClosed()`, before the console sleeps; the
  count shows when the lid opens again.
- Restart the game (F5 in the PC host). The name, the count and the binding come back.

The PC host saves to `%APPDATA%\duality\inputsave\` unless `DUALITY_SAVE_DIR` names another folder.

## To measure on a DSi

How long a store takes on a real SD card (melonDS with a DLDI image took 2.5 ms for another game's
42-byte save):

| Console | Card | Store time |
|---|---|---|
| DSi (DSi mode) | | |
| DS, flashcart | | |

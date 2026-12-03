# Course chapter 1: the machine

The example for [The machine at a glance](../../../site/onboarding/machine.md). One screen shows
the console's mode, the ARM9 cycles the last frame used against the frame's budget (1,120,380 on
a DS), and how many frames the screen has repeated because the work didn't fit.

Build and run: `run` in this folder (melonDS), or open the project in the editor.

What to try:

- Press Up a few times. Each press adds 10,000 fx12 multiplications to every frame. Watch the
  cycles grow until they pass the budget: from then on frames repeat, the count goes up, and the
  ball, which moves 2 pixels a frame, slows down.
- Note how many presses fit. Then run it in melonDS in DSi mode (Config > Emu settings > Console
  type: DSi, with DSi BIOS and firmware files): the clock is twice as fast, so about twice as many
  presses fit.
- Run it on the PC host (the editor's Play here). The cycles shown there come from the PC's own
  clock and fit far more work: time a game on the DS, not on the PC.

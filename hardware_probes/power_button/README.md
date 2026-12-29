# Power button probe (C2 step 4)

Answers what the DSi's power chip does when the ARM7 doesn't act on a press. Results:
docs/console-plan.md, C2 step 4.

It is also the pattern for a hardware check that reports to the PC by itself, so nobody reads
numbers off the screen:

- **On the DSi** (`source/main.c`): every result is a numbered line, kept in RAM and appended to a
  file on the SD card (closed after each line, so the last one before a power cut survives). On start
  the probe loads the previous run's file as `prev| ...` lines. It joins Wi-Fi as dlreceive does and
  answers `get N` on UDP port 21102 with `run <id> <count>` and lines N onward. The frame wait
  yields (`cothread_yield_irq`): `swiWaitForVBlank` halts the CPU and starves dswifi's thread.
- **On the PC** (`listen.py OUT.txt --to ADDRESS`): asks about every 100 ms and appends each new line
  with the PC's time; when the DSi stops answering it notes when it was last heard. Pass the DSi's
  address (dlsend prints it): the broadcast it also tries didn't reach the DSi on the owner's PC.
- **Sending**: `tools\dlsend.cmd duality-power-probe.nds` while dlreceive is open on the DSi.

Build with `build.cmd` in this folder.

# Camera turn

Records what a DSi's outer camera sees while the player turns around: about 210 grey pictures of 128x96 in 25
seconds. They show, on the PC, whether the shift from one picture to the next is enough to keep an object in
place (docs/engine-pieces-plan.md, E10d).

1. `build DEBUG=1`, then send `build/ds-debug/camera_turn.nds` with `dlsend ... --watch` and keep its output.
2. On the DSi: press A and follow the text on the screen. The recording is saved
   on the SD card (`data/camera_turn/turn.bin`), then sent, again and again. After a restart, B sends it again.
3. `python decode.py LOG... FOLDER`.

   Or take `turn.bin` from the card: `python decode.py turn.bin FOLDER`.

**Sending crashed with BlocksDS 2.0.1** (2026-12-28): two data aborts in dswifi's lwIP, both while `lwip_send`
was in `tcp_output`, after 17 s at 4 lines a frame and after 1.6 s at 2. libnds's threads interrupt each other,
and dswifi's (priority 32, the game's is 0) ran lwIP's timers without lwIP's lock, so a timer could finish or
change a send that the game was in the middle of. BlocksDS 2.1.0 reworked that: the same program sent 29,250
lines in 4 minutes with none lost, until it was quit.

The pictures show your room. Keep them in `build/`, which git ignores.

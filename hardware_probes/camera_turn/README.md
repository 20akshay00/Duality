# Camera turn

Records what a DSi's outer camera sees while the player turns around: about 210 grey pictures of 128x96 in 25
seconds. They show, on the PC, whether the shift from one picture to the next is enough to keep an object in
place (docs/engine-pieces-plan.md, E10d).

1. `build DEBUG=1`, then send `build/ds-debug/camera_turn.nds` with `dlsend ... --watch` and keep its output.
2. On the DSi: press A and follow the text on the screen. The recording is saved
   on the SD card (`data/camera_turn/turn.bin`), then sent, again and again. After a restart, B sends it again.
3. `python decode.py LOG... FOLDER`.

   Or take `turn.bin` from the card: `python decode.py turn.bin FOLDER`. For now that is the way that works.

**Sending crashes** (2026-12-28, cause not known): two data aborts in the lwIP of dswifi 0.4.2, both while
`lwip_send` was in `tcp_output`. The first after 17 s at 4 lines a frame with the camera on: the connection's
`current_msg` was null after `tcp_output` returned (api_msg.c:1790). The second after 1.6 s at 2 lines a frame
with the camera off: the last segment waiting for an acknowledgement had a bad header address (tcp_out.c:1393).
Both look like the connection changing, or its memory being overwritten, during a send. Read in the
disassembly: `wifi_lwip_update` runs lwIP's timers without its lock, but no wait was found inside a send that
would let that thread in, and no interrupt that enters lwIP. Next: a program that only logs, without the camera.

The pictures show your room. Keep them in `build/`, which git ignores.

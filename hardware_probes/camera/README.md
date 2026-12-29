# DSi camera probe (E10a)

Answers what E10's engine part needs to know and the headers can't say: docs/engine-pieces-plan.md,
"E10 DSi cameras". It needs a DSi; on a DS or in melonDS's DS mode it measures the copies and stops.

- **What it runs**, by itself: each camera's start-up, rate, and first 60 pictures; three ways to start
  the next picture; pictures straight into VRAM; what they cost the ARM9's memory reads; a 640x480 photo
  as YUV and as RGB. All of it once alone, then again with Wi-Fi joined and duality's power button
  handler in place. Then a live picture on the top screen: A changes the camera, the power button ends.
- **What it reports**: numbered lines, on the bottom screen, in `sd:/camera_probe.txt` (each line is
  closed at once, and a line comes before every call that could hang), and to the PC, with the pictures.
  The next run starts with the previous one's lines as `prev|`.
- **Running it**: open dlreceive on the DSi, `tools\dlsend.cmd duality-camera-probe.nds`, then
  `python -u listen.py OUT_FOLDER --to ADDRESS` with the address dlsend prints.

The pictures show whatever the cameras see. They stay on the SD card (`camera_probe_photo.raw`) and in
OUT_FOLDER.

Build with `build.cmd` in this folder.

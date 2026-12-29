# Testing on a DSi

melonDS runs a game close to a DSi, but cache bugs, slow card saves and frame times differ on the real console.
The editor can send a build to a DSi over Wi-Fi and show what the game prints there, so you can test without
copying files to the SD card.

## Getting the DSi ready

The DSi runs a small receiver program, `dlreceive.nds`. In a release's zip it is in the `dsi_link/receive`
folder, and the release page also has it as a separate download. If you cloned the repository instead, run
`build` in that folder to make it. Copy it to the DSi's SD card once, and start it from TWiLight Menu++, which
lists it as "duality receiver", whenever you want to test.

The PC and the DSi must be on the same network, and the network must let them reach each other. A phone or PC
hotspot with a WPA2 password works. The DSi keeps WPA2 networks in System Settings > Internet > Connection
Settings > Advanced Setup, slots 4 to 6. Its own connection test may fail at the last step because Nintendo's
servers are gone, and the network still works for duality.

## Playing a build on the DSi

In the editor, pick the Play target DSi (Wi-Fi) and press Play. The editor makes a debug build, finds the DSi
running dlreceive and sends the build. The first time, dlreceive shows a four-digit pairing code that you type in the
editor, and the editor keeps it for that DSi.

The game starts as soon as the build has arrived. Press Play again and the new build replaces the running one.
To quit back to dlreceive, press the power button or hold L, R, Start and Select.

From a terminal, `tools\dlsend` does the same with a build you made with `build DEBUG=1`:

```bat
tools\dlsend build\ds-debug\mygame.nds --watch
```

`--code 1234` passes the pairing code, `--to ADDRESS` picks one DSi when several answer, and `dlsend --find`
lists the DSis it can see.

## Reading the game's log

`debug::log` writes a line to the log, printf-style:

```cpp
debug::log("lanterns lit: %d of %d", lit_, lanternCount);
```

On a DSi running a debug build, each line goes over Wi-Fi to the editor's Output panel. With `dlsend --watch`
it goes to the terminal, and `dlsend --watch` without a ROM watches a game that is already running. The same
call prints to the terminal on the PC host and to melonDS's log, so a line you add once works everywhere.

The game sends some messages without any `debug::log` call:

| Message | Where it shows |
|---|---|
| frames shown and dropped, mean and slowest frame time, 3D polygon and vertex counts, once a second | the DSi panel, as a strip of the last minute; `dlsend --watch --frames` |
| a panic, with its message, file and line | Output and Problems; `PANIC at file:line` in dlsend |
| the game starting, and lines that were lost | Output; dlsend |
| the DSi resetting or losing the network | dlsend prints "Lost the DSi" and looks for it again |

To check something on the console, log it at the moment it happens and include the values, such as
`debug::log("saved %d bytes in %u us", size, micros)`. A line with the numbers answers the question without anyone
reading the DSi's screen.

## Limits

- Only debug builds carry the Wi-Fi link. A release build has none of the code and logs nowhere on a console.
- The debug build is still optimised, but the link costs a little time each frame. The DSi panel's tooltip shows
  how much (the link's milliseconds a frame), so subtract it when you measure.
- The DSi holds unsent lines in an 8 KB queue. Logging every frame fills it, and the lines that don't fit are
  dropped and counted. Log events, not every frame.
- Each line costs a formatted print, so keep `debug::log` out of code you are timing.
- A line is lost if the console resets or loses power before it was sent. For a freeze or a power cut, write the
  lines to the SD card as well, as the probes in `hardware_probes/` do.

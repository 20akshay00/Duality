# Sound and streamed music

The DS has 16 hardware sound channels, mixed by the hardware and driven by the ARM7, the DS's
second processor. Duality plays sound with Maxmod, a DS sound library that runs on the ARM7, so
mixing and module playback cost the ARM9's frame nothing. A game has four kinds of sound, and
dlscene decides the kind of each file in `sounds/` at build time:

| Kind | Source | Where it lives | Played by |
|---|---|---|---|
| Effect | `.wav`, `.ogg`, `.mp3` up to 10 s | RAM, in the soundbank | Maxmod |
| Module | `.xm`, `.it`, `.s3m`, `.mod` | RAM, in the soundbank | Maxmod's module players |
| Stream | a recording longer than 10 s | the ROM's files, read as it plays | Maxmod's stream, fed by duality's decoder |
| Chip sound | `NAME.sfx.json` | 44 bytes in the program | the tone and noise channels |

A sound's name is its path under `sounds/` without the extension, such as `"music/dark"`. Games play
sounds with `audio::play(name)` for one-off effects, `audio::playMusic(name, frames)` for music, or
an `AudioStreamPlayer` node. The guide [Sound effects and music](../guides/sound.md) shows how.

## Effects and modules

dlscene decodes WAV, Ogg and MP3 files at build time (dr_wav, stb_vorbis, dr_mp3), makes them mono,
and resamples them to at most 22,050 Hz, 16-bit. Maxmod's `mmutil` packs them with the modules
into `soundbank.bin`, and a generated `sound.cpp` holds the bank and a table from names to IDs.
dlscene checks every sound name a scene file uses. Effects are marked interruptible, so a new effect
may take the channel of an old one when all are busy.

Maxmod has one music player, so changing the music fades the old song out and the new one in over
the given number of frames. Module jingles play on Maxmod's second player, which takes modules of at
most 4 channels, and the music is lowered while a jingle plays.

## Panning and volumes

Each hardware channel has its own volume and pan. `audio::play` and `audio::startEffect` take both, with
the pan from -1 (left) to 1 (right), and the platform layer turns them into Maxmod's 0 to 255 or a chip
channel's 0 to 127. An effect a node keeps hold of can change while it plays. The three player nodes hold
an `EffectPlayback` (`audio/effect_playback.h`), which starts the effect, sends a new volume or pan when
one differs from what was sent last, and counts the frames to its end. An `audio::play` effect keeps the
levels it started with, because Maxmod drops the handle of an effect it may interrupt.

`AudioStreamPlayer2D` and `AudioStreamPlayer3D` work out both levels from a place, each frame, in
`engineProcess()`:

| Node | Volume falls to 0 over | Pan |
|---|---|---|
| `AudioStreamPlayer2D` | `maxDistance` pixels from the middle of the screen the node is on | the node's x across that screen, full at its edges |
| `AudioStreamPlayer3D` | `maxDistance` metres from the current `Camera3D` | the sound's direction along the camera's right axis, eased to the middle within a metre |

The 2D node finds its screen with `screenPlaceOf` (`nodes/2d/on_screen/screen_place.h`), which
`ScreenAnchor2D` also uses, so a `Camera2D` moves the sound and a `CanvasLayer` holds it still. A camera
has no view until the end of its first frame, so a 2D sound started before then waits for it. In melonDS a playing 2D sound costs the ARM9 about 25 µs
a frame and a 3D one about 35 µs. The 3D node walks the tree to find the current camera, so its cost grows
with the nodes that come before a camera marked `current`.

`audio::setMusicVolume` and `audio::setEffectsVolume` are the two volumes of an options menu. The
music's multiplies the song's fades and ducking, and each jingle. The effects' multiplies every effect
as it starts, and the players send their effects' new levels in the next frame. `audio::needsFrame()`
keeps that frame from being skipped as idle. Both are 1 when a game starts, and a game that saves them
sets them again.

## Streamed music

A recording longer than 10 seconds becomes a stream unless `sounds/NAME.import.json` says
`"stream": false`. The import file also sets `"loopStart"`, `"rate"` and `"mono"`. dlscene encodes
a stream as IMA-ADPCM, 4 bits a sample, at most 32,768 Hz, in blocks of 1 KB that each carry the
decoder's state (`audio/stream_format.h`). A loop jumps to the block that holds its start and skips
the frames before it. The encoded file goes into the ROM's files as `sounds/NAME.dls`.

`audio::update()`, once a frame in the main loop, reads blocks from the ROM into a ring of 32 slots
(32 KB, about one second, `audio/music_stream.h`). Maxmod's stream interrupt, on hardware timer 0,
calls `fill`, which decodes from the ring into Maxmod's buffer at about 2 % of the ARM9's time. The
main loop and the interrupt share two counters, and each counter is written by one side only,
because the ARM9 has no atomic read-modify-write instruction. When the ring runs dry, the music
pauses, and the resource monitor counts a gap. One stream plays at a time. A song's start reads only
4 blocks, and each update after it at most 4 more, until the ring is full: reading the whole ring at
once took about 13 ms in melonDS, a dropped frame whenever a song started.

## Chip sounds

Channels 8 to 13 can make a square wave and channels 14 and 15 noise, each set by three numbers:
rate, volume and duty. A chip sound describes one in the manner of sfxr: wave, frequency, slide,
vibrato, arpeggio, duty sweep and an envelope, in seconds, hertz and semitones. dlscene compiles the
file into a 44-byte `ChipSound`, and `ChipVoice` (`audio/chip_voice.h`) turns it into each frame's
rate, volume and duty in integer maths. The DS, the PC host, the editor's preview and the tests all
use that one stepper.

A game with chip sounds locks squares 8 and 9 and noise 14 and 15 away from Maxmod at start-up
(`audio/chip_channels.h`), and Maxmod keeps the other 12. When both channels of a kind are busy, the
older sound is cut off. Only changed values are sent to the ARM7 each frame.

## The microphone

The microphone is input. `input::micLevel()` gives the loudness from 0 to 1, and the `Mic` button is
held while the level is above a threshold, so an action such as `"blow": ["Mic", "X"]` also works on
a console without a microphone. A recording is sound, so `audio::startRecording` and
`audio::playRecording` handle it, into a buffer the game owns. The DS samples at 8192 Hz into a
double buffer of 2 x 128 samples, and each half is invalidated in the ARM9's cache before it is
read, because the ARM7 writes it behind the cache. The microphone listens only in frames that
ask for it (`input::micWanted()`).

Turning on a DSi's microphone takes the ARM7 a third of a second the first time, because libnds waits in a loop
for the audio codec to power up. The engine sends the request itself and takes the reply on a later frame, since
libnds's `soundMicRecord` stops the game until then. During that time the ARM7 answers nothing else, so the stylus,
X, Y, and new sounds can lag, and a card read makes the game wait. A streamed song holds off its reads and plays
from its buffer. After a slow first start, the microphone stays on at 512 samples a second when nobody listens,
which takes about 3% of the ARM7's time, so a later start is quick.

## The PC host

The PC host runs Maxmod's headless build, its own software mixer, from the same soundbank, so IDs,
loops and module playback match the DS. Streams use the same decoder, mixed into the SDL audio
output. `platform/pc/ds_sound/` holds the parts of the mix that need no SDL, so the tests check their
left and right levels: `chip_mixer.h` mixes the square and noise channels, which `psg_channel.h` models
after GBATEK, at the level a full-scale effect has, and `sample_mixer.h` the recordings played back. A
replay can write its whole sound to a file ([PC host](pc-host.md#replays)), and `tools/sound_levels.py`
reads the left and right levels from it.

## Decisions

**Maxmod on both platforms.** Mixing runs on the ARM7, and the PC hears the same bank through
Maxmod's headless build. libnds's own sample playback was rejected because it plays no music, and
libxm7 because it plays only XM modules. The cost is Maxmod's limits: one music player, and jingles
of at most 4 channels.

**Effects and modules in RAM, long recordings streamed.** Effects must start at once, overlap and
repeat, and a module needs all its instruments loaded. A two-minute recording would take 5.3 MB,
more than the DS's 4 MB of RAM, so it streams from the ROM. The cost is the ring's 32 KB and about
2 % of the ARM9 while music plays.

**Chip channels locked at start-up.** Locking a channel cuts Maxmod's note on it, and the lock and
the start of a chip sound travel to the ARM7 as separate commands. Locking per sound was rejected
because the lock could then cut the chip sound itself. The cost is four channels fewer for Maxmod in
every game that has chip sounds.

**8192 Hz for the microphone.** On a DSi, libnds reads each sample by busy-waiting on the codec with
interrupts off, for about 61 µs. At 16384 Hz the ARM7 never left that interrupt, and the ARM9 hung
at the next message to it. At 8192 Hz the ARM7 keeps about half its time.

**Two volumes, no buses.** An options menu needs the music and the effects apart, and the functions
name what they set. Godot's named buses were rejected because the DS adds its channels in hardware,
with no stage between them where a bus could hold an effect. The cost is that a game wanting a third
group, such as voices, multiplies those players' `volume` itself.

**Effects are mono.** A recording in stereo is averaged when it is converted, and `pan` places it. A
stereo effect would take two of the 16 channels each time it plays.

**A linear fall with distance.** The volume reaches 0 at `maxDistance`, so the editor can draw the range
as a circle and a sound outside it is silent. Godot's curve with an attenuation exponent was rejected
because it needs a power function each frame for a difference that is hard to hear on the DS's speakers.

## Folders

- `duality/audio/`: playback, music fades, the stream's format and ring, chip voices, recordings
- `duality/nodes/audio/`: `AudioStreamPlayer`, `AudioStreamPlayer2D`, `AudioStreamPlayer3D`
- `duality/platform/nds/audio.cpp`, `microphone.cpp`: Maxmod, the chip channels and the microphone on the DS
- `duality/platform/pc/audio.cpp`, `ds_sound/`: headless Maxmod and the chip channels on the PC
- `duality/asset_pipeline/sound/`: decoding, import settings, the stream encoder, chip sound files and presets
- `third_party/maxmod/`: the vendored headless Maxmod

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
an `AudioStreamPlayer` node.

## Effects and modules

dlscene decodes WAV, Ogg and MP3 files at build time (dr_wav, stb_vorbis, dr_mp3), makes them mono,
and resamples them to at most 22,050 Hz, 16-bit. Maxmod's `mmutil` packs them with the modules
into `soundbank.bin`, and a generated `sound.cpp` holds the bank and a table from names to IDs.
dlscene checks every sound name a scene file uses. Effects are marked interruptible, so a new effect
may take the channel of an old one when all are busy.

Maxmod has one music player, so changing the music fades the old song out and the new one in over
the given number of frames. Module jingles play on Maxmod's second player, which takes modules of at
most 4 channels, and the music is lowered while a jingle plays.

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
read, because the ARM7 writes it behind the cache. The microphone is powered only in frames that
ask for it (`input::micWanted()`).

## The PC host

The PC host runs Maxmod's headless build, its own software mixer, from the same soundbank, so IDs,
loops and module playback match the DS. Streams use the same decoder, mixed into the SDL audio
output. `platform/pc/ds_sound/psg_channel.h` models the square and noise channels after GBATEK and
adds them to the mix at the level a full-scale effect has.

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

## Folders

- `duality/audio/`: playback, music fades, the stream's format and ring, chip voices, recordings
- `duality/nodes/audio/`: `AudioStreamPlayer`
- `duality/platform/nds/audio.cpp`, `microphone.cpp`: Maxmod, the chip channels and the microphone on the DS
- `duality/platform/pc/audio.cpp`, `ds_sound/`: headless Maxmod and the chip channels on the PC
- `duality/asset_pipeline/sound/`: decoding, import settings, the stream encoder, chip sound files and presets
- `third_party/maxmod/`: the vendored headless Maxmod

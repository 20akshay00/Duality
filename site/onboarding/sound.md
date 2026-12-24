# Sound

In Godot you rarely think about how many sounds play at once. You add an AudioStreamPlayer, call
`play()`, and the engine mixes whatever you start in software, on a processor with time to spare.
Music is usually an Ogg file of a few megabytes, and nobody minds.

The DS mixes its sound in hardware, and that hardware has a fixed number of voices. It also has
4 MB of memory for everything, so a few megabytes of music would be most of the machine. Those two
facts shape how DS games sound, and once you see them, the chiptune feel of so many of those games
starts to make sense.

## Sixteen channels

Remember from the first chapter that the sound hardware is wired to the {term}`ARM7`, not to the
processor your game runs on. When your game plays a sound, the ARM9 drops a message into the
{term}`IPC FIFO` and the ARM7 does the rest. What it drives is a set of
{term}`sound channels <sound channel>`, and there's a fixed number of them:

**16 sound channels.**

A channel plays one sound at a time. It reads a recording from main RAM one {term}`sample` after
another, at its own {term}`sample rate`, with its own volume and its own place between the left and
right speakers, and it can loop. The hardware adds all 16 together and sends the result to the
speakers 32,768 times a second. Nothing is mixed in software, so sound costs your game's processor
almost nothing, but there's no seventeenth voice either.

A channel reads its recording in one of three forms. 16-bit {term}`PCM` stores every sample as a
16-bit number, the way a WAV file does, and 8-bit PCM stores half as much and sounds grainier.
{term}`IMA-ADPCM` stores each sample in 4 bits, as the change from the sample before, so it's a
quarter of 16-bit's size and still sounds close to it.

That's what every channel can do. Six of them can do one more thing, and two others another, and
those two extras are behind the sound of a great many DS games.

## Chip sounds

Channels 8 to 13 can make a square wave by themselves, and channels 14 and 15 can make noise, with no
recording at all. This part of the hardware is the {term}`PSG`, the same kind of sound the NES and
the Game Boy made. A square-wave channel needs three numbers, how fast it steps (the pitch), how loud
it is, and its {term}`duty cycle`, which is how much of each wave is high and turns the tone from thin
to round. A noise channel needs the first two.

Change those numbers over time and you get a sound effect. duality calls that a chip sound, and a
chip sound is a small file, `sounds/NAME.sfx.json`, with a starting pitch, a slide, a vibrato, an
envelope and a few more numbers. Press a button and listen:

<div data-widget="chip-sounds">This demonstration needs JavaScript.</div>

Each of those was the handful of numbers printed under the plot, with no sample data at all. The
pitch moves in steps because the engine changes the channel once a frame, 60 times a second, and
that stepping is a large part of what makes it sound 8-bit. A chip sound's Inspector in the editor
has the same buttons, plus Mutate and a slider for each number, so you can start from a kind and
adjust it by ear.

A game with chip sounds keeps four channels for them from the start, two square-wave (8 and 9) and
two noise (14 and 15). When both of a kind are busy, the newer sound cuts off the one that started
first. That leaves 12 channels for everything else, and the biggest user of those is the music.

## Music that fits

A recording costs its length. One minute of mono at 22,050 samples a second, in 16 bits, is 2.5 MB,
and remember that a DS game's whole program can be at most 3.5 MB. So DS music is mostly not a
recording at all. It's a {term}`tracker module`, a few short instrument samples plus the notes
that play them, like sheet music that comes with its own instruments. The ARM7 reads the notes and
starts each instrument on a channel at the right pitch, so a song's size is its instruments and its
notes, not its length. The looping song in this chapter's example is 7 KB.

There's another way out, which is to leave the recording where it is. The ROM can carry files after
the program, which stay on the cartridge (or the SD card) until the game reads them.
{term}`Streaming <streaming>` reads such a file a little at a time into a small buffer while a
channel plays from that buffer. For a song of three minutes, the choices come to this:

| The song as | In the program (3.5 MB at most) | In the ROM's files |
|---|---|---|
| a tracker module (this chapter's song) | 7 KB | nothing |
| a recording kept in RAM, 16-bit mono | 7.6 MB, so it doesn't fit | nothing |
| a streamed recording, stereo | 40 KB of buffers | 5.6 MB |

Streaming has a price too. The file takes 32 KB of the ROM for every second of stereo, about 1 KB is
read from the cartridge each frame, and decoding it takes roughly 2% of the ARM9's time. (The
channels could decode IMA-ADPCM themselves, but not from a buffer that keeps being refilled, so the
ARM9 does it.) And it only works for music, one sound played from start to end that doesn't mind
starting a moment late. Effects must start on the frame you ask for them, overlap and repeat, so
they stay in RAM, and modules stay in RAM because any note may call any instrument.

In duality the choice is mostly made for you by the file. A tracker file under `sounds/` (`.xm`,
`.it`, `.s3m`, `.mod`) is music in RAM. A recording (`.wav`, `.ogg`, `.mp3`) longer than 10 seconds
is streamed, and a shorter one is an effect, kept in RAM as 16-bit mono at up to 22,050 samples a
second. A `sounds/NAME.import.json` beside a recording overrides that with `"stream": true` or
`false`, and sets a loop point (`"loopStart"`, in seconds, so an intro plays once), a lower `"rate"`,
or `"mono"` for half the size. Both kinds of music play the same way, through
`audio::playMusic("music/title")` or an AudioStreamPlayer, so you can change your mind later
without touching code.

With the music settled, what happens when the song and the effects want the same channels?

## When the channels run out

A song takes as many channels as it has, and effects take the free ones. With chip sounds in the
game and a song of eight channels playing, that leaves four for effects, and a busy moment can
easily want more.

Something has to give, and duality decides what by how you started the sound. Effects you start with
`audio::play` are fire and forget, and duality tells the ARM7 they may be interrupted, so a new
sound that finds no free channel takes one of theirs. Effects played by an AudioStreamPlayer node are
never cut short, and neither are the song's notes. When only those are left, a new sound isn't
played at all. Pick a song and start some effects:

<div data-widget="sound-channels">This demonstration needs JavaScript.</div>

With a song of eight channels and chip sounds in the game, the fifth sound of the burst took the
channel of the lowest-numbered `audio::play` effect still playing, which stopped mid-sound. The hums
kept their channels to the end, and with enough of them every channel is held and the burst isn't
heard at all.

So use `audio::play` for short effects, which lose little when they're cut because they were nearly
over anyway, and an AudioStreamPlayer for the few sounds that must be heard in full, like a voice line
or an engine's hum. The node is the one you know from Godot, with `volume`, `pitch`, `autoplay` and
`loop`, plus `fade` (in frames) and `jingle`, which plays a short module over the music and lowers
the music meanwhile. And when you write or pick a song for a DS game, remember that every channel
it uses is one fewer for the effects.

## The microphone

Between the screens sits a microphone, and like the speakers it belongs to the ARM7. Its converter
gives 12-bit samples, and duality has the ARM7 take 8,192 of them a second into a buffer in main
RAM, but only while the game is using it, because sampling keeps the ARM7 busy.

There are two ways to use it. `input::micLevel()` says how loud it is, from 0 to 1, where a blow is
near 1, speech is around 0.2 to 0.6 and a quiet room is under 0.05. The microphone is also a button,
so `{ "blow": ["Mic", "X"] }` in `input.json` makes an action that blowing holds, and a player
without a microphone presses X instead. Or the game can record, with `audio::startRecording` into a
buffer it owns (8 KB a second), and play the recording back as an effect with
`audio::playRecording`, at any pitch. On the PC host, holding M over the window counts as a blow.

## What you can change

- The files under `sounds/`. A module is music, a recording over 10 seconds is streamed music, a
  shorter one is an effect, and a `.sfx.json` is a chip sound, edited in the Inspector.
- A recording's `sounds/NAME.import.json`: `"stream"`, `"loopStart"`, `"rate"`, `"mono"`.
- `audio::play(name, volume, pitch, pan)` for effects that may be cut, with the pan from -1 (left) to 1
  (right); `audio::playMusic`,
  `audio::stopMusic` and `audio::playJingle` for music, with fades in frames.
- {doc}`AudioStreamPlayer <../reference/audiostreamplayer>` for sounds the game controls: music
  that carries across scenes, a jingle whose end it waits for (`finished`), effects never cut short.
- {doc}`AudioStreamPlayer2D <../reference/audiostreamplayer2d>` and
  {doc}`AudioStreamPlayer3D <../reference/audiostreamplayer3d>` for effects that come from a place in the
  world, panned and faded as the camera moves.
- `audio::setMusicVolume` and `audio::setEffectsVolume`, for an options menu.
- `input::micLevel()`, the `Mic` button in `input.json`, and `audio::startRecording` /
  `audio::playRecording`.

## Try it

Open `examples/course/09-sound` and run it, in melonDS or on a DS. A song of eight channels plays from
the start. Press A for an effect, B and X for a square-wave and a noise chip sound, and then Y for a
burst of ten rising effects, one every three frames. Each lasts up to half a second, so they'd
overlap, but only four channels are free. The fifth takes the first one's channel, and from then on
each new one lands on that same channel (the lowest-numbered effect still playing), so the second,
third and fourth ring out while the later ones cut each other short. Press R first and the low effect it starts, played by an AudioStreamPlayer, keeps
going right through the burst. Select swaps the module for a 25-second recording streamed from the
ROM's files, 810 KB of them against the module's 7 KB, and the screen shows how loud the microphone
hears you.

Every number in this chapter, with where it comes from, is on [Numbers and sources](numbers.md).

Next, time and memory, and how to find out where your frame went.

"""Writes the showcase's music and the pond's bell into sounds/ (python make_sounds.py; the music needs
ffmpeg on PATH).

sounds/music/hub.ogg: a short original tune, synthesised here (a soft pad, a plucked
arpeggio, a bass), two bars of intro and then an eight-bar loop. It's a recording longer
than 10 seconds, so the build streams it from the ROM's files (docs/learning/streaming.html);
sounds/music/hub.import.json sets the loop point after the intro. (Ogg, not MP3: an MP3
starts with a few dozen milliseconds of the encoder's padding, which would move the loop.)

sounds/pond/bell.wav: one stroke of a small bell, an effect of 1.5 seconds (python make_sounds.py bell
writes it alone, without ffmpeg).
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
MUSIC = os.path.join(HERE, "sounds", "music")
RATE = 32768
BPM = 96
BEAT = 60.0 / BPM
BAR = 4 * BEAT
INTRO_BARS, LOOP_BARS = 2, 8

# Chords (MIDI notes), one per bar: intro, then the loop.
CHORDS = [[57, 60, 64], [55, 59, 62]] + [[57, 60, 64], [53, 57, 60], [48, 52, 55], [55, 59, 62],
                                         [57, 60, 64], [53, 57, 60], [50, 53, 57], [52, 56, 59]]


def hz(note):
    return 440.0 * 2 ** ((note - 69) / 12.0)


def render():
    total = int((INTRO_BARS + LOOP_BARS) * BAR * RATE)
    left = [0.0] * total
    right = [0.0] * total

    def add(start, seconds, freq, level, pan, shape):
        first = int(start * RATE)
        for i in range(int(seconds * RATE)):
            n = first + i
            if n >= total:
                break
            t = i / RATE
            v = level * shape(t, freq)
            left[n] += v * (1 - pan)
            right[n] += v * pan

    def pad(t, f):  # two detuned sines, slow swell and release
        env = min(1.0, t / 0.4) * max(0.0, 1.0 - max(0.0, t - BAR + 0.3) / 0.3)
        return env * 0.5 * (math.sin(2 * math.pi * f * t) + math.sin(2 * math.pi * f * 1.004 * t))

    def pluck(t, f):  # a bright tone that decays
        return math.exp(-t * 6) * (math.sin(2 * math.pi * f * t) + 0.3 * math.sin(4 * math.pi * f * t))

    def bass(t, f):
        return math.exp(-t * 2.5) * math.sin(2 * math.pi * f * t)

    for bar, chord in enumerate(CHORDS):
        start = bar * BAR
        for note in chord:
            add(start, BAR, hz(note), 0.06, 0.5, pad)
        add(start, BAR, hz(chord[0] - 12), 0.22, 0.5, bass)
        if bar >= INTRO_BARS:  # the arpeggio joins after the intro
            order = [0, 1, 2, 1, 2, 0, 1, 2]
            for step in range(8):
                note = chord[order[step]] + 12
                add(start + step * BEAT / 2, BEAT * 1.5, hz(note), 0.12, 0.25 + 0.5 * (step % 2), pluck)
    peak = max(max(abs(v) for v in left), max(abs(v) for v in right))
    scale = 0.8 / peak
    return [int(v * scale * 32767) for v in left], [int(v * scale * 32767) for v in right]


def write_bell():
    """A bell's stroke: partials at a small bell's ratios, the higher ones dying sooner."""
    rate, seconds = 16384, 1.5
    partials = [(1.0, 0.5, 2.5), (2.0, 0.25, 3.5), (2.76, 0.2, 5.0), (5.4, 0.1, 9.0)]
    samples = []
    for i in range(int(rate * seconds)):
        t = i / rate
        v = sum(level * math.exp(-decay * t) * math.sin(2 * math.pi * 660 * ratio * t)
                for ratio, level, decay in partials)
        samples.append(int(v * min(1.0, (seconds - t) / 0.1) * 0.8 * 32767))
    folder = os.path.join(HERE, "sounds", "pond")
    os.makedirs(folder, exist_ok=True)
    with wave.open(os.path.join(folder, "bell.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", s) for s in samples))
    print("wrote sounds/pond/bell.wav (%.1f s)" % seconds)


def main():
    write_bell()
    if sys.argv[1:] == ["bell"]:
        return
    os.makedirs(MUSIC, exist_ok=True)
    left, right = render()
    with tempfile.TemporaryDirectory() as tmp:
        wav = os.path.join(tmp, "hub.wav")
        with wave.open(wav, "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(b"".join(struct.pack("<hh", a, b) for a, b in zip(left, right)))
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav, "-c:a", "libvorbis", "-q:a", "3",
                        os.path.join(MUSIC, "hub.ogg")], check=True)
    with open(os.path.join(MUSIC, "hub.import.json"), "w", newline="\n") as f:
        json.dump({"loopStart": round(INTRO_BARS * BAR, 3)}, f)
        f.write("\n")
    print("wrote sounds/music/hub.ogg (%.1f s, loop from %.2f s)" % ((INTRO_BARS + LOOP_BARS) * BAR,
                                                                     INTRO_BARS * BAR))


if __name__ == "__main__":
    main()

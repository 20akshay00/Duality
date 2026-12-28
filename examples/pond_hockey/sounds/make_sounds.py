# Makes the match's sound effects (sounds/*.wav), synthesised here from tones and noise so nothing is
# taken from elsewhere. Mono, 22,050 Hz, 16-bit. Run from this folder with any Python 3:
#
#     python make_sounds.py
#
# strike     a paddle on the puck: a short, hard clack
# bank       the puck on the packed snow round the ice: a dull knock
# drop       the puck put down on the ice: two small taps
# goal       this player's goal: a bell, two notes up
# conceded   the other player's goal: a muffled bell, two notes down
# won        the match won: four bell notes up
# lost       the match lost: three muffled notes down

import math
import random
import struct
import wave

RATE = 22050
rng = random.Random(7)

# (times the note's pitch, loudness, seconds until it has faded to a third)
BELL = [(1, 1.0, 0.30), (2, 0.55, 0.22), (2.4, 0.30, 0.14), (3, 0.22, 0.10), (4.5, 0.15, 0.05)]
MUFFLED = [(1, 1.0, 0.20), (2, 0.20, 0.09), (3, 0.06, 0.04)]


def write(name, samples, peak=0.85):
    loudest = max(abs(s) for s in samples)
    with wave.open(name + ".wav", "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(s / loudest * peak * 32767)) for s in samples))


def ring(seconds, pitch, partials):
    """A struck thing: tones that fade each at its own speed, and to nothing at the end."""
    n = int(seconds * RATE)
    fade_out = int(0.01 * RATE)
    return [sum(loud * math.exp(-i / RATE / fade) * math.sin(2 * math.pi * pitch * times * i / RATE)
                for times, loud, fade in partials) * min(1, i / 20, (n - i) / fade_out)
            for i in range(n)]


def click(seconds, cutoff, fade):
    """The moment of the blow: noise below `cutoff` Hz, fading to a third in `fade` seconds."""
    a = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    n, y, out = int(seconds * RATE), 0.0, []
    for i in range(n):
        y += a * (rng.uniform(-1, 1) - y)
        out.append(y * math.exp(-i / RATE / fade) * (n - i) / n)
    return out


def place(*parts):
    """Adds up (seconds from the start, loudness, samples)."""
    out = [0.0] * max(int(at * RATE) + len(s) for at, _, s in parts)
    for at, loud, samples in parts:
        first = int(at * RATE)
        for i, s in enumerate(samples):
            out[first + i] += s * loud
    return out


CLACK = [(1, 1.0, 0.016), (1.73, 0.7, 0.011), (2.91, 0.4, 0.007)]
write("strike", place((0, 1.0, ring(0.11, 1150, CLACK)), (0, 0.9, click(0.03, 7000, 0.004))))
write("bank", place((0, 1.0, ring(0.13, 210, [(1, 1.0, 0.028), (1.6, 0.4, 0.016)])),
                    (0, 1.4, click(0.09, 1400, 0.016))))
tap = place((0, 1.0, ring(0.08, 820, CLACK)), (0, 0.5, click(0.02, 5000, 0.004)))
write("drop", place((0, 1.0, tap), (0.07, 0.45, tap)))

E5, A5, C6, E6 = 659.3, 880.0, 1046.5, 1318.5
write("goal", place((0, 0.8, ring(0.5, A5, BELL)), (0.11, 1.0, ring(0.8, E6, BELL))))
write("conceded", place((0, 1.0, ring(0.4, E5 / 2, MUFFLED)), (0.14, 1.0, ring(0.6, A5 / 4, MUFFLED))))
write("won", place((0, 0.7, ring(0.5, A5 / 2, BELL)), (0.13, 0.8, ring(0.5, C6 / 2, BELL)),
                   (0.26, 0.9, ring(0.5, E5, BELL)), (0.39, 1.0, ring(1.1, A5, BELL))))
write("lost", place((0, 1.0, ring(0.5, E5 / 2, MUFFLED)), (0.2, 1.0, ring(0.5, C6 / 4, MUFFLED)),
                    (0.4, 1.0, ring(0.8, A5 / 4, MUFFLED))))
print("sounds: wrote strike, bank, drop, goal, conceded, won, lost")

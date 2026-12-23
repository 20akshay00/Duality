"""Makes the lantern courtyard tutorial's sound effects (python make_sounds.py; no packages needed).

Synthesised from tones and noise, so nothing is taken from elsewhere. Mono, 22,050 Hz, 16-bit, as the
soundbank wants. Writes the same files into this folder's sounds/ and the starter's
(../lantern_courtyard_start/sounds/), so the two never differ.

pickup   a lantern picked up: two bell notes, a fifth apart
flare    the flare: a rising rush of noise with a bright shimmer on top
caught   the wisp's touch: a low tone sliding down under cold noise
lit      all five lanterns: a short rising arpeggio of bells
"""
import math
import os
import random
import struct
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
OUTPUTS = [os.path.join(HERE, "sounds"), os.path.join(HERE, "..", "lantern_courtyard_start", "sounds")]
RATE = 22050
rng = random.Random(9)


def write(name, samples):
    peak = max(1e-9, max(abs(s) for s in samples))
    scale = 0.85 / peak
    data = b"".join(struct.pack("<h", int(max(-1, min(1, s * scale)) * 32767)) for s in samples)
    for folder in OUTPUTS:
        os.makedirs(folder, exist_ok=True)
        with wave.open(os.path.join(folder, name + ".wav"), "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(data)
    print("wrote sounds/%s.wav (%.2f s)" % (name, len(samples) / RATE))


def bell(freq, seconds, start=0.0, total=None):
    """A bell: a sine with two quieter overtones, struck and dying away."""
    n = int((total or seconds + start) * RATE)
    out = [0.0] * n
    for i in range(int(start * RATE), min(n, int((start + seconds) * RATE))):
        t = i / RATE - start
        env = math.exp(-t * 5) * min(1.0, t * 400)
        out[i] = env * (math.sin(2 * math.pi * freq * t) + 0.4 * math.sin(2 * math.pi * freq * 2.76 * t) * math.exp(-t * 8)
                        + 0.2 * math.sin(2 * math.pi * freq * 5.4 * t) * math.exp(-t * 14))
    return out


def add(*tracks):
    n = max(len(t) for t in tracks)
    return [sum(t[i] for t in tracks if i < len(t)) for i in range(n)]


def lowpass(samples, amount):
    out, y = [], 0.0
    for s in samples:
        y += (s - y) * amount
        out.append(y)
    return out


def pickup():
    return add(bell(880, 0.6, 0.0, 0.75), bell(1320, 0.6, 0.09, 0.75))


def flare():
    n = int(0.7 * RATE)
    noise = [rng.uniform(-1, 1) for _ in range(n)]
    rush = []
    y = 0.0
    for i, s in enumerate(noise):
        t = i / RATE
        cut = 0.03 + 0.25 * min(1.0, t / 0.25)                  # the filter opens: the rush rises
        y += (s - y) * cut
        env = min(1.0, t / 0.05) * math.exp(-max(0.0, t - 0.2) * 6)
        rush.append(y * env)
    shimmer = [0.25 * math.sin(2 * math.pi * (1800 + 900 * i / n) * i / RATE) * math.exp(-i / RATE * 5) *
               (0.5 + 0.5 * math.sin(2 * math.pi * 23 * i / RATE)) for i in range(n)]
    return add(rush, shimmer)


def caught():
    n = int(1.1 * RATE)
    out = []
    phase = 0.0
    noise = lowpass([rng.uniform(-1, 1) for _ in range(n)], 0.08)
    for i in range(n):
        t = i / RATE
        freq = 220 * (0.5 ** (t / 0.9))                         # down an octave over 0.9 s
        phase += 2 * math.pi * freq / RATE
        env = min(1.0, t / 0.02) * math.exp(-t * 2.5)
        out.append(env * (math.sin(phase) + 0.3 * math.sin(phase * 2.01) + 0.5 * noise[i]))
    return out


def lit():
    notes = [523.25, 659.25, 783.99, 1046.5]
    return add(*[bell(f, 0.8, 0.12 * k, 1.3) for k, f in enumerate(notes)])


write("pickup", pickup())
write("flare", flare())
write("caught", caught())
write("lit", lit())

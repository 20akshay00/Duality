# Makes the look test's sound effects (sounds/*.wav), synthesised here from noise and tones so nothing is
# taken from elsewhere. Mono, 22,050 Hz, 16-bit, as the soundbank wants (docs/learning/sound.html).
# Run from this folder with any Python 3:
#
#     python make_sounds.py
#
# step       a soft footfall on grass: a low thump and a short brush of filtered noise
# jump       cloth and air: a quick rising swish
# land       a heavier thump with a scuff
# cast       the staff's swing: a whoosh rising then cut, with a faint shimmer
# fire       the spray: a roar of low noise with crackles, 0.6 s (restarted while casting)
# burn       the brambles flaring: a rush of fire with dense crackles, fading over 1.2 s

import math
import random
import struct
import wave

RATE = 22050
rng = random.Random(5)


def write(name, samples):
    peak = max(1e-9, max(abs(s) for s in samples))
    scale = 0.85 / peak
    with wave.open(name + ".wav", "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s * scale)) * 32767)) for s in samples))


def noise(n):
    return [rng.uniform(-1, 1) for _ in range(n)]


def lowpass(x, cutoff):
    """One-pole low-pass; cutoff in Hz, or a function of the sample index for a sweep."""
    out, y = [], 0.0
    for i, s in enumerate(x):
        c = cutoff(i) if callable(cutoff) else cutoff
        a = 1 - math.exp(-2 * math.pi * c / RATE)
        y += a * (s - y)
        out.append(y)
    return out


def highpass(x, cutoff):
    low = lowpass(x, cutoff)
    return [s - l for s, l in zip(x, low)]


def envelope(n, attack, decay_shape=2.0):
    """Rises over `attack` seconds, then falls to 0 at the end along a power curve."""
    a = max(1, int(attack * RATE))
    return [i / a if i < a else (1 - (i - a) / max(1, n - a)) ** decay_shape for i in range(n)]


def tone(n, f0, f1, shape=1.0):
    """A sine sliding from f0 to f1 Hz."""
    out, phase = [], 0.0
    for i in range(n):
        f = f0 + (f1 - f0) * (i / n) ** shape
        phase += 2 * math.pi * f / RATE
        out.append(math.sin(phase))
    return out


def crackles(n, per_second, length=0.004):
    """Sparse sharp clicks of random height: the pops of burning wood."""
    out = [0.0] * n
    for _ in range(int(per_second * n / RATE)):
        at = rng.randrange(n)
        h = rng.uniform(0.3, 1.0) * rng.choice((-1, 1))
        for k in range(int(length * RATE)):
            if at + k < n:
                out[at + k] += h * math.exp(-k / (length * RATE / 4)) * rng.uniform(-1, 1)
    return out


def mix(*parts):
    n = max(len(p) for p, _ in parts)
    return [sum(p[i] * g for p, g in parts if i < len(p)) for i in range(n)]


def times(x, env):
    return [a * b for a, b in zip(x, env)]


def seconds(s):
    return int(s * RATE)


# step: 90 ms
n = seconds(0.09)
write("step", mix((times(tone(n, 120, 70), envelope(n, 0.004, 3)), 0.8),
                  (times(lowpass(highpass(noise(n), 400), 2500), envelope(n, 0.002, 4)), 0.6)))

# jump: 180 ms
n = seconds(0.18)
write("jump", times(lowpass(highpass(noise(n), 300), lambda i: 600 + 3500 * i / n), envelope(n, 0.03, 2)))

# land: 160 ms
n = seconds(0.16)
write("land", mix((times(tone(n, 90, 45), envelope(n, 0.003, 2.5)), 1.0),
                  (times(lowpass(noise(n), 1800), envelope(n, 0.002, 3)), 0.7)))

# cast: 350 ms
n = seconds(0.35)
swoosh = times(lowpass(highpass(noise(n), 250), lambda i: 400 + 5000 * (i / n) ** 1.5), envelope(n, 0.22, 1.2))
shimmer = times(tone(n, 900, 1800), [0.5 + 0.5 * math.sin(2 * math.pi * 30 * i / RATE) for i in range(n)])
write("cast", mix((swoosh, 1.0), (times(shimmer, envelope(n, 0.25, 1.0)), 0.12)))

# fire: 600 ms, nearly flat so restarts join
n = seconds(0.6)
roar = lowpass(noise(n), 700)
flat = [min(1.0, i / seconds(0.03), (n - i) / seconds(0.05)) for i in range(n)]
write("fire", times(mix((roar, 1.0), (highpass(crackles(n, 40), 1500), 0.5)), flat))

# burn: 1.2 s
n = seconds(1.2)
rush = lowpass(noise(n), lambda i: 2500 - 1800 * i / n)
write("burn", times(mix((rush, 1.0), (highpass(crackles(n, 120), 1200), 0.8)), envelope(n, 0.05, 1.6)))
print("sounds: wrote step, jump, land, cast, fire, burn")

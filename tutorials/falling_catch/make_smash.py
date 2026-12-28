"""Makes sounds/smash.wav, crockery breaking on a floor: python make_smash.py

A burst of noise for the hit, then short high rings, one for each piece that bounces.
"""
import array
import math
import os
import random
import wave

RATE = 16000
HERE = os.path.dirname(os.path.abspath(__file__))

rand = random.Random(4)
sound = [0.0] * int(RATE * 0.45)
for i in range(len(sound)):
    t = i / RATE
    sound[i] += rand.uniform(-1, 1) * 0.7 * math.exp(-t * 45) + math.sin(2 * math.pi * 170 * t) * 0.5 * math.exp(-t * 40)
for ring in range(14):
    start = int(RATE * 0.28 * rand.random() ** 1.6)
    pitch, loud, fade = rand.uniform(1900, 5600), rand.uniform(0.1, 0.3), rand.uniform(25, 60)
    for i in range(start, len(sound)):
        t = (i - start) / RATE
        sound[i] += loud * math.exp(-t * fade) * (math.sin(2 * math.pi * pitch * t) + 0.5 * math.sin(5.1 * pitch * t))
peak = max(map(abs, sound))
samples = array.array("h", [int(v / peak * 22000 * min(1, (len(sound) - i) / 800)) for i, v in enumerate(sound)])
for folder in ("sounds", os.path.join("..", "falling_catch_start", "sounds")):
    with wave.open(os.path.join(HERE, folder, "smash.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(samples.tobytes())

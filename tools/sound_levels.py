"""sound_levels: the left and right levels of a replay's sound, for checking panning and volumes.

    python tools/sound_levels.py DUMP              every 10 frames
    python tools/sound_levels.py DUMP 0-99 180-299 one line per range of frames

DUMP is what the PC host writes with the environment variable DUALITY_AUDIO_DUMP set, in a replay (raw
signed 8-bit stereo at 32,768 Hz, one 60th of a second per frame). Levels are root mean squares, in the
8-bit output's units; peaks are the loudest sample.
"""

import array
import sys

FRAME = 32768 // 60


def levels(samples, first, last):
    """(left RMS, right RMS, left peak, right peak) of frames first..last."""
    out = []
    for side in (0, 1):
        s = samples[first * FRAME * 2 + side:(last + 1) * FRAME * 2:2]
        out.append(((sum(v * v for v in s) / len(s)) ** 0.5 if s else 0.0, max((abs(v) for v in s), default=0)))
    return out[0][0], out[1][0], out[0][1], out[1][1]


def main(argv):
    if len(argv) < 2:
        sys.exit(__doc__)
    with open(argv[1], "rb") as f:
        samples = array.array("b", f.read())
    frames = len(samples) // 2 // FRAME
    ranges = [tuple(int(n) for n in r.split("-")) for r in argv[2:]] or \
        [(f, min(f + 9, frames - 1)) for f in range(0, frames, 10)]
    print("frames       left  right   peaks")
    for first, last in ranges:
        left, right, left_peak, right_peak = levels(samples, first, last)
        print("%4d-%-4d %7.2f %6.2f   %d %d" % (first, last, left, right, left_peak, right_peak))


if __name__ == "__main__":
    main(sys.argv)

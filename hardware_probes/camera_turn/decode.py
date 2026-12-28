"""Turns turn_recorder.h's log lines into turn.npz: pictures (N x 96 x 128, 0 to 62) and times (ms).

    python decode.py turn.bin FOLDER     (from the SD card: data/camera_turn/turn.bin)
    python decode.py LOG... FOLDER

Several logs of the same recording are put together.

Needs numpy and Pillow. Also writes sheet.png, every 8th picture. The pictures show a room: keep FOLDER in
build/, which git ignores.
"""

import pathlib
import re
import sys

import numpy as np
from PIL import Image

WIDTH, HEIGHT, LINE = 128, 96, 192
LINES = WIDTH * HEIGHT // LINE
MAX_PICTURES = 240


def read_file(path):
    data = np.fromfile(path, np.uint8)
    count = int(data[:4].view("<i4")[0])
    first = 4 + 4 * MAX_PICTURES
    times = data[4:first].view("<u4")[:count].astype(int)
    return data[first:].reshape(MAX_PICTURES, HEIGHT, WIDTH)[:count], times


def read_logs(paths):
    text = "\n".join(pathlib.Path(log).read_bytes().decode("latin-1") for log in paths)
    found, times = {}, {}
    for match in re.finditer(r"P (\d+) (\d+) (\d+) ([0-n]{%d})\s" % LINE, text):
        picture, ms, line = (int(match[i]) for i in (1, 2, 3))
        found[picture, line] = np.frombuffer(match[4].encode(), np.uint8) - ord("0")
        if times.setdefault(picture, ms) != ms:
            sys.exit("these logs are of different recordings")
    said = re.search(r"turn: recorded (\d+) pictures", text)
    count = int(said[1]) if said else max(times, default=-1) + 1
    missing = [(p, n) for p in range(count) for n in range(LINES) if (p, n) not in found]
    print(f"{count} pictures, {len(missing)} of {count * LINES} lines missing")
    if count == 0 or missing:
        sys.exit(1)
    pictures = np.stack([np.concatenate([found[p, n] for n in range(LINES)]).reshape(HEIGHT, WIDTH)
                         for p in range(count)])
    return pictures, np.array([times[p] for p in range(count)])


def main():
    sources, folder = sys.argv[1:-1], pathlib.Path(sys.argv[-1])
    pictures, ms = read_file(sources[0]) if sources[0].endswith(".bin") else read_logs(sources)
    print(f"{len(pictures)} pictures in {ms[-1] / 1000:.1f} s")
    folder.mkdir(parents=True, exist_ok=True)
    np.savez_compressed(folder / "turn.npz", pictures=pictures, times=ms)
    shown = pictures[::8]
    rows = [np.hstack([shown[i] if i < len(shown) else np.zeros_like(shown[0]) for i in range(r, r + 6)])
            for r in range(0, len(shown), 6)]
    Image.fromarray(np.vstack(rows) * 4).save(folder / "sheet.png")
    print(f"between pictures: {np.diff(ms).mean():.0f} ms on average, {np.diff(ms).max()} at most")


if __name__ == "__main__":
    main()

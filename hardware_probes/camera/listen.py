"""PC side of the camera probe (E10a, docs/engine-pieces-plan.md).

    python -u listen.py OUT_FOLDER --to ADDRESS [--seconds N]

Asks the probe on the DSi for its log lines ("get N", UDP port 21102) and appends them to
OUT_FOLDER/log.txt with the PC's time. When the probe says "pictures ready" it fetches them and
writes OUT_FOLDER/NAME.png, then goes on with the log. ADDRESS is the DSi's (dlsend prints it).
"""

import argparse
import pathlib
import socket
import struct
import time
import zlib

PORT = 21102
CHUNK = 1024
IN_FLIGHT = 4  # requests sent before waiting for their answers
SILENCE_S = 3.0


def write_png(path, width, height, rgb):
    rows = b"".join(b"\0" + rgb[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", header) + part(b"IDAT", zlib.compress(rows))
                     + part(b"IEND", b""))


def to_rgb(picture_format, data):
    out = bytearray()
    if picture_format == "rgb15":
        for (p,) in struct.iter_unpack("<H", data):
            out += bytes(((p >> shift) & 31) * 255 // 31 for shift in (0, 5, 10))
        return bytes(out)
    for y0, u, y1, v in struct.iter_unpack("4B", data):  # yuv422: Y0 U Y1 V
        u, v = u - 128, v - 128
        for y in (y0, y1):
            out += bytes(min(255, max(0, int(c)))
                         for c in (y + 1.402 * v, y - 0.344 * u - 0.714 * v, y + 1.772 * u))
    return bytes(out)


def ask(sock, target, request, prefix, tries=40):
    """Sends `request` until an answer starting with `prefix` comes; None if none does."""
    for _ in range(tries):
        sock.sendto(request.encode(), target)
        end = time.time() + 0.15
        while time.time() < end:
            try:
                data, _ = sock.recvfrom(2048)
            except (socket.timeout, ConnectionResetError):
                break
            if data.startswith(prefix):
                return data
    return None


def fetch_bytes(sock, target, index, size):
    """The picture's bytes, or None after 10 s without a new piece."""
    pieces = {}
    missing = list(range(0, size, CHUNK))
    last_new = time.time()
    while missing:
        for offset in missing[:IN_FLIGHT]:
            sock.sendto(f"picture {index} {offset}".encode(), target)
        for _ in range(IN_FLIGHT):
            try:
                data, _ = sock.recvfrom(2048)
            except (socket.timeout, ConnectionResetError):
                break
            head, _, body = data.partition(b"\n")
            words = head.split()
            if len(words) == 3 and words[0] == b"picture" and int(words[1]) == index:
                offset = int(words[2])
                if offset not in pieces and len(body) == min(CHUNK, size - offset):
                    pieces[offset] = body
                    last_new = time.time()
        missing = [offset for offset in missing if offset not in pieces]
        if time.time() - last_new > 10:
            return None
    return b"".join(pieces[offset] for offset in sorted(pieces))


def fetch_pictures(sock, target, folder, note):
    listing = ask(sock, target, "pictures", b"pictures ")
    if listing is None:
        note("no answer to the picture list")
        return
    for index, entry in enumerate(listing.decode().splitlines()[1:]):
        name, picture_format, width, height = entry.split()
        width, height = int(width), int(height)
        start = time.time()
        data = fetch_bytes(sock, target, index, width * height * 2)
        if data is None:
            note(f"picture {name}: the DSi stopped answering")
            continue
        (folder / f"{name}.raw").write_bytes(data)
        write_png(folder / f"{name}.png", width, height, to_rgb(picture_format, data))
        note(f"picture {name}: {width}x{height} {picture_format}, fetched in {time.time() - start:.1f} s")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=pathlib.Path)
    parser.add_argument("--to", required=True, help="the DSi's address")
    parser.add_argument("--port", type=int, default=PORT)
    parser.add_argument("--seconds", type=float, default=900)
    args = parser.parse_args()
    args.folder.mkdir(parents=True, exist_ok=True)

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(0.1)
    target = (args.to, args.port)
    out = open(args.folder / "log.txt", "a", encoding="utf-8", buffering=1)

    def note(text):
        line = f"{time.strftime('%H:%M:%S')} {text}"
        print(line, flush=True)
        out.write(line + "\n")

    run, next_line, last_heard = None, 0, None
    end = time.time() + args.seconds
    note(f"listening to {args.to}")
    while time.time() < end:
        try:
            sock.sendto(f"get {next_line}".encode(), target)
            data, _ = sock.recvfrom(2048)
        except (OSError, socket.timeout):
            if last_heard and time.time() - last_heard > SILENCE_S:
                note("the DSi went silent")
                last_heard = None
            continue
        text = data.decode("latin-1").splitlines()
        if not text or not text[0].startswith("run "):
            continue
        last_heard = time.time()
        if text[0].split()[1] != run:
            run, next_line = text[0].split()[1], 0
            note(f"run {run}")
            continue  # these lines may start past the new run's first
        for entry in text[1:]:
            index, _, line = entry.partition(" ")
            if index.isdigit() and int(index) == next_line:
                note(line)
                next_line += 1
                if line.endswith("| pictures ready") and not line.startswith("prev|"):
                    fetch_pictures(sock, target, args.folder, note)
        time.sleep(0.05)
    note("stopped")


if __name__ == "__main__":
    main()

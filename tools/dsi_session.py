"""dsi_session: sends check ROMs to a DSi one after another and keeps what each reports.

    python tools/dsi_session.py FOLDER ROM.nds [ROM.nds ...]

Open dlreceive on the DSi, before or after starting this: it waits up to 15 minutes for the DSi, and nobody has to
touch the console again. Each ROM is a debug build that plays by itself, from `build CHECKS=LIST DEBUG=1` or `build REPLAY=FILE
DEBUG=1`, and each takes the place of the one before. Its log goes to FOLDER/NAME.log, which
tools/compare_checks.py reads. The next ROM goes out when the last one says it has ended, or stops with a message,
or has said nothing for two minutes.

Needs build/tools/dlsend.exe (tools\\dlsend.cmd makes it) and a DSi that was paired once.
"""
import os
import queue
import re
import subprocess
import sys
import threading
import time

DLSEND = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "tools", "dlsend.exe")
# How a ROM's last line reads. A CHECKS= ROM logs the replay's line after every check, and ends with "end".
REPLAY_ENDED = re.compile(r"^replay \S+: worst frame|panic", re.IGNORECASE)
CHECKS_ENDED = re.compile(r"^end$|panic", re.IGNORECASE)
CHECKS_START = re.compile(r"^runs \d+ \(load ")
CHECKS = re.compile(r"^(runs \d+ \(load |start \d+/\d+ )")
WAIT_FOR_DSI, SILENCE, AFTER_END = 15 * 60, 120, 4  # seconds


def wait_for_dsi():
    until = time.time() + WAIT_FOR_DSI
    while time.time() < until:
        if subprocess.run([DLSEND, "--find"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
            return True
        time.sleep(3)
    return False


def watch(log_path):
    """Keeps the DSi's lines until the ROM has ended; returns why it stopped listening."""
    process = subprocess.Popen([DLSEND, "--watch"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               encoding="utf-8", errors="replace")
    lines = queue.Queue()
    threading.Thread(target=lambda: [lines.put(line) for line in process.stdout], daemon=True).start()
    why, last, end_at, ended, whole = "", time.time(), None, REPLAY_ENDED, True
    with open(log_path, "w", encoding="utf-8", newline="\n") as log:
        while not why:
            try:
                line = lines.get(timeout=1).rstrip()
            except queue.Empty:
                line = None
            now = time.time()
            if line is not None:
                last = now
                log.write(line + "\n")
                log.flush()
                print("  " + line[:150], flush=True)
                if CHECKS.search(line):
                    # Heard from the middle on (the watch joined late): the ROM repeats its report every ten seconds.
                    whole = bool(CHECKS_START.search(line)) or (whole and ended is CHECKS_ENDED)
                    ended = CHECKS_ENDED
                if end_at is None and ended.search(line) and (whole or line != "end"):
                    end_at = now + AFTER_END  # a panic's message takes a few lines
            if end_at is not None and now >= end_at:
                why = "ended"
            elif now - last > SILENCE:
                why = "silent for %d s" % SILENCE
            elif process.poll() is not None and lines.empty():
                why = "the watch stopped"
    process.kill()
    return why


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    folder, roms = sys.argv[1], sys.argv[2:]
    if not os.path.isfile(DLSEND):
        sys.exit("dsi_session: no %s: run tools\\dlsend.cmd once" % os.path.normpath(DLSEND))
    for rom in roms:
        if not os.path.isfile(rom):
            sys.exit("dsi_session: no file %s" % rom)
    os.makedirs(folder, exist_ok=True)
    failed = 0
    for number, rom in enumerate(roms, 1):
        name = "%d_%s" % (number, os.path.splitext(os.path.basename(rom))[0])
        print("%d of %d: %s, waiting for the DSi" % (number, len(roms), rom), flush=True)
        if not wait_for_dsi():
            sys.exit("dsi_session: no DSi answered for %d minutes" % (WAIT_FOR_DSI // 60))
        if subprocess.run([DLSEND, rom]).returncode != 0:
            sys.exit("dsi_session: sending failed")
        why = watch(os.path.join(folder, name + ".log"))
        print("%s: %s" % (name, why), flush=True)
        failed += why != "ended"
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

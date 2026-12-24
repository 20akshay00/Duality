"""PC side of the local wireless probe (C3a step 1, docs/console-plan.md); the same as power_button's.

    python listen.py OUT.txt [--to ADDRESS] [--seconds N]

Asks the probe on the DSi for its log lines ("get N", UDP port 21102) about every 100 ms and
appends each new line to OUT.txt with the PC's time. The probe answers only after its local test
(about a minute), once it has rejoined the saved network. Until it hears the DSi it asks by broadcast on
the hotspot (Windows lets the answer to its own broadcast in without a firewall rule); after that,
directly. On some PCs the broadcast doesn't reach the DSi (2026-12-22): --to ADDRESS (dlsend
prints it) asks that address as well. When the DSi stops answering for 1.5 s it notes when it last heard it, which is close to
when the power went, and goes back to asking by broadcast for the next run.
"""

import argparse
import socket
import time

PORT = 21102
BROADCAST = "192.168.137.255"  # the Windows hotspot's network
SILENCE_S = 1.5


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out")
    parser.add_argument("--to", help="the DSi's address, asked as well as the broadcast")
    parser.add_argument("--seconds", type=float, default=3600)
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    sock.settimeout(0.1)
    out = open(args.out, "a", encoding="utf-8", buffering=1)

    def note(text):
        line = f"{time.strftime('%H:%M:%S')}.{int(time.time() * 1000) % 1000:03d} {text}"
        print(line, flush=True)
        out.write(line + "\n")

    dsi = None  # address of the DSi once heard
    run = None
    next_line = 0
    last_heard = 0.0
    end = time.time() + args.seconds
    note("listening")
    while time.time() < end:
        try:
            request = f"get {next_line}".encode()
            for target in [dsi] if dsi else [BROADCAST] + ([args.to] if args.to else []):
                sock.sendto(request, (target, PORT))
        except OSError as error:
            note(f"send failed: {error}")
            time.sleep(1)
            continue
        deadline = time.time() + 0.1
        while time.time() < deadline:
            try:
                data, sender = sock.recvfrom(2048)
            except (socket.timeout, ConnectionResetError):
                break
            text = data.decode("latin-1").splitlines()
            if not text or not text[0].startswith("run "):
                continue
            this_run = text[0].split()[1]
            if this_run != run:
                run, next_line = this_run, 0
                note(f"DSi {sender[0]}, run {run}")
            dsi = sender[0]
            last_heard = time.time()
            for entry in text[1:]:
                index, _, line = entry.partition(" ")
                if index.isdigit() and int(index) == next_line:
                    note(line)
                    next_line += 1
        if dsi and time.time() - last_heard > SILENCE_S:
            heard = time.strftime("%H:%M:%S", time.localtime(last_heard))
            note(f"DSi silent: last heard {heard}.{int(last_heard * 1000) % 1000:03d}")
            dsi = None
    note("stopped")


if __name__ == "__main__":
    main()

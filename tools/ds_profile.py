"""ds_profile: where the DS spends a replay, by function.

    python tools/ds_profile.py FILE ELF                    the costliest functions
    python tools/ds_profile.py FILE ELF --thumb            the costliest Thumb ones (no 64-bit products there)
    python tools/ds_profile.py FILE ELF --function NAME    NAME's instructions, each with its cost

`build PROFILE=1 REPLAY=replays/FILE.txt` makes build/ds-profile/NAME.nds and NAME.elf. The ROM plays the
replay and writes duality_profile.bin to the card's root. FILE is that file, or a melonDS card image (.img)
that holds one, in which case the last profile in the image counts: delete the image before a run to be sure.

Times are microseconds a frame, averaged over the replay, and include what interrupts add. One sample is
taken every 0.24 ms, so a function near the bottom of the list is a rough figure. Needs the ARM tools
(nm, objdump) of Wonderful's toolchain: WONDERFUL_TOOLCHAIN, else C:/msys64/opt/wonderful.
"""
import argparse
import bisect
import collections
import os
import re
import struct
import subprocess
import sys

MAGIC = b"DL DS PROFILE 01"
BUS_MHZ = 33.513982
ITCM, MAIN_RAM = 0x01FF0000, 0x02000000
WAITS = ("swiWaitForVBlank", "swiIntrWait", "swiHalt", "CP15_WaitForInterrupt", "cothread")


def tool(name):
    for root in (os.environ.get("WONDERFUL_TOOLCHAIN", ""), "C:/msys64/opt/wonderful", "/opt/wonderful"):
        for suffix in (".exe", ""):
            path = "%s/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-%s%s" % (root, name, suffix)
            if root and os.path.isfile(path):
                return path
    sys.exit("ds_profile: no arm-none-eabi-%s (set WONDERFUL_TOOLCHAIN)" % name)


def output(*command):
    return subprocess.run(command, capture_output=True, text=True, encoding="utf-8", check=True).stdout.splitlines()


class Profile:
    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        at = data.rfind(MAGIC)
        if at < 0:
            sys.exit("ds_profile: no profile in %s" % path)
        period, self.frames, self.elsewhere, itcm, main = struct.unpack_from("<5I", data, at + 16)
        at += 16 + 20
        if at + 2 * (itcm + main) > len(data):
            sys.exit("ds_profile: the profile in %s is cut short" % path)
        self.counts = {}
        for start, count, base in ((at, itcm, ITCM), (at + 2 * itcm, main, MAIN_RAM)):
            for i, n in enumerate(struct.unpack_from("<%dH" % count, data, start)):
                if n:
                    self.counts[base + 4 * i] = n
        self.sample_us = period / BUS_MHZ / self.frames


class Symbols:
    """The functions by address, and which code is ARM ($a) or Thumb ($t)."""

    def __init__(self, elf):
        self.functions, self.modes = [], []
        for line in output(tool("nm"), "-n", "-C", "--special-syms", elf):
            parts = line.split(" ", 2)
            if len(parts) < 3:
                continue
            address = int(parts[0], 16) & ~1
            if parts[2][:2] in ("$a", "$t", "$d"):
                self.modes.append((address, parts[2][:2]))
            elif parts[1] in "tTwW":
                self.functions.append((address, parts[2]))

    @staticmethod
    def at(table, address):
        # A counter covers 4 bytes: a Thumb function may start in the middle of them.
        i = bisect.bisect_right(table, (address + 2, "\uffff")) - 1
        return table[i][1] if i >= 0 else "?"


def show_functions(profile, symbols, thumb_only, count):
    costs = collections.Counter()
    for address, n in profile.counts.items():
        costs[symbols.at(symbols.functions, address), symbols.at(symbols.modes, address)] += n
    us = profile.sample_us
    waiting = profile.elsewhere + sum(n for (name, _), n in costs.items() if name.startswith(WAITS))
    working = sum(costs.values()) + profile.elsewhere - waiting
    thumb = sum(n for (name, mode), n in costs.items() if mode == "$t" and not name.startswith(WAITS))
    print("%d frames. A frame: %.0f us working (%.0f in Thumb code), %.0f us waiting or in the BIOS" %
          (profile.frames, working * us, thumb * us, waiting * us))
    rows = [((name, mode), n) for (name, mode), n in costs.most_common()
            if not name.startswith(WAITS) and (mode == "$t" or not thumb_only)]
    for (name, mode), n in rows[:count]:
        print("%8.1f us %5.1f%%  %s %s" % (n * us, 100 * n / max(working, 1), "T" if mode == "$t" else " ", name[:140]))


def show_instructions(profile, elf, wanted):
    for line in output(tool("nm"), "-C", "-S", elf):
        parts = line.split(" ", 3)
        if len(parts) == 4 and parts[2] in "tTwW" and wanted in parts[3]:
            break
    else:
        sys.exit("ds_profile: no function with '%s' in its name" % wanted)
    start, size = int(parts[0], 16) & ~1, int(parts[1], 16)
    print("%s, %d bytes (two Thumb instructions in the same 4 bytes show the same cost)" % (parts[3], size))
    for line in output(tool("objdump"), "-d", "-C", "--no-show-raw-insn", "--start-address=%d" % start,
                       "--stop-address=%d" % (start + size), elf):
        m = re.match(r"\s*([0-9a-f]+):\s*(.*)", line)
        if m:
            n = profile.counts.get(int(m[1], 16) & ~3, 0)
            print("%8s  %s" % ("%.1f" % (n * profile.sample_us) if n else "", m[2][:110]))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file")
    parser.add_argument("elf")
    parser.add_argument("--function", metavar="NAME")
    parser.add_argument("--thumb", action="store_true")
    parser.add_argument("--count", type=int, default=40)
    options = parser.parse_args()
    profile = Profile(options.file)
    if options.function:
        show_instructions(profile, options.elf, options.function)
    else:
        show_functions(profile, Symbols(options.elf), options.thumb, options.count)


if __name__ == "__main__":
    main()

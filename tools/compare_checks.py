"""compare_checks: one console's report of a CHECKS= ROM against another's (duality/replay_checks.h).

    python tools/compare_checks.py EXPECTED REPORT

EXPECTED is usually melonDS's and REPORT a DSi's. Each is the card's duality_checks.txt, a melonDS card image that
holds one, or the log a debug build sent (dlsend --watch), where other text may stand around the lines.
Both must come from the same build. Exits with 1 if a state differs, a check is missing, or one didn't end.
"""
import re
import sys

LINE = re.compile(r"\b(runs \d+ \(load .*|start \d+/\d+ \S+|state \S+ [0-9a-f]{8} [0-9a-f]{8}|times \S+ .*|end)$")


def read(path):
    with open(path, "rb") as f:
        data = f.read()
    # A card image keeps the copies written before, of this run and of earlier ones: the last run's longest.
    best = (-1, 0, 0)
    for m in re.finditer(rb"runs (\d+) \(load ", data):
        end = data.find(b"\0", m.start())
        end = len(data) if end < 0 else end
        best = max(best, (int(m[1]), end - m.start(), m.start()))
    _, length, start = best
    text = data[start:start + length].decode("utf-8", "replace")
    report = {"runs": "", "state": {}, "times": {}, "started": [], "ended": False}
    for line in text.splitlines():
        found = LINE.search(line.rstrip())
        if not found:
            continue
        words = found[1].split(" ", 2)
        if words[0] == "runs":
            report["runs"] = found[1]
        elif words[0] == "start" and words[2] not in report["started"]:
            report["started"].append(words[2])
        elif words[0] == "state":
            report["state"][words[1]] = words[2]
        elif words[0] == "times" and words[2] not in report["times"].setdefault(words[1], []):
            report["times"][words[1]].append(words[2])
        elif words[0] == "end":
            report["ended"] = True
    if not report["started"]:
        sys.exit("compare_checks: no checks in %s" % path)
    return report


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    expected, got = read(sys.argv[1]), read(sys.argv[2])
    print(got["runs"])
    bad = 0
    for name in expected["started"]:
        want, have = expected["state"].get(name), got["state"].get(name)
        if name not in got["started"]:
            verdict = "NOT RUN"
        elif not have:
            verdict = "DID NOT END"
        elif have != want:
            verdict = "STATE DIFFERS: %s, expected %s" % (have, want)
        else:
            verdict = "ok"
        bad += verdict != "ok"
        print("%-26s %s" % (name, verdict))
        for times in got["times"].get(name, []):
            print("%-26s   %s" % ("", times))
    if not got["ended"]:
        print("the report has no end: the ROM stopped, or was still running")
    print("%d of %d checks reach the expected state" % (len(expected["started"]) - bad, len(expected["started"])))
    sys.exit(1 if bad or not got["ended"] else 0)


if __name__ == "__main__":
    main()

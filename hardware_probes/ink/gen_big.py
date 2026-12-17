# Generates an ink JSON story of N knots, each with LINES dialogue lines (one speaker tag each)
# and two choices that lead on, from the structure inklecate emitted for simple.json.
import json, random, sys

N, LINES = int(sys.argv[1]), int(sys.argv[2])
random.seed(1)
WORDS = ("the wizard toad cellar salt silence candle lantern tower stairs old damp stone spell "
         "familiar careful jar know polite friend brass cold desk look again manners rare").split()

def line():
    return " ".join(random.choice(WORDS) for _ in range(random.randint(6, 12))).capitalize() + "."

def choice_block(knot, idx, text):
    return ["ev", {"^->": f"{knot}.0.{idx+2}.$r1"}, {"temp=": "$r"}, "str", {"->": ".^.s"},
            [{"#n": "$r1"}], "/str", "/ev", {"*": f".^.^.c-{idx}", "flg": 18},
            {"s": ["^" + text, {"->": "$r", "var": True}, None]}]

def choice_body(knot, idx, target):
    return ["ev", {"^->": f"{knot}.0.c-{idx}.$r2"}, "/ev", {"temp=": "$r"},
            {"->": f".^.^.{idx+2}.s"}, [{"#n": f"$r2"}], "\n", {"->": target}, {"#f": 5}]

knots = {}
for i in range(N):
    k = f"k{i}"
    body = []
    for _ in range(LINES):
        body += ["^" + line(), "#", "^speaker:" + random.choice(["wizard", "narrator", "toad"]), "/#", "\n"]
    nxt = f"k{i+1}" if i + 1 < N else "fin"
    alt = f"k{i+2}" if i + 2 < N else "fin"
    # content list, then the two choice blocks at indices len(body), len(body)+1
    content = body + [choice_block(k, 0, "Ask more."), choice_block(k, 1, "Leave.")]
    # fix the choice blocks' own path indices to where they actually sit
    for j in range(2):
        blk = content[len(body) + j]
        blk[1] = {"^->": f"{k}.0.{len(body)+j}.$r1"}
    c0 = choice_body(k, 0, nxt); c0[4] = {"->": f".^.^.{len(body)}.s"}
    c1 = choice_body(k, 1, alt); c1[4] = {"->": f".^.^.{len(body)+1}.s"}
    knots[k] = [content + [{"c-0": c0, "c-1": c1}], None]
knots["fin"] = ["^The end.", "\n", "end", None]

story = {"inkVersion": 21,
         "root": [[{"->": "k0"}, ["done", {"#n": "g-0"}], None], "done", {**knots}],
         "listDefs": {}}
json.dump(story, open(sys.argv[3], "w"))

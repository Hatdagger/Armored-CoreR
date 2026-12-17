#!/usr/bin/env python3
"""Checks data/arena/acr-arena.txt (ACR ARENA) against an import's parts:
every part known, the build legal (acr_gen1_fit_check's rules), options
within the core's slots, names and profiles short enough.
    python3 -I tools/arena/acr_arena_check.py data/arena/acr-arena.txt <import>/parts"""
import glob, os, sys, tomllib

FRAMES = ("circle", "shield", "diamond", "hex", "square")
PATTERNS = ("plain", "split", "quarter", "stripe", "ring", "chevron")
SLOTS = ["head", "core", "arms", "legs", "generator", "fcs", "booster", "back", "back", "blade", "hand"]

def load(root):
    parts = {}
    for f in glob.glob(root + "/**/*.toml", recursive=True):
        raw = open(f, encoding="utf-8").read()
        try: d = tomllib.loads(raw)
        except tomllib.TOMLDecodeError:   # some imports repeat a key (hit_flash); the game keeps the first
            seen, keep = set(), []
            for ln in raw.split("\n"):
                k = ln.split("=", 1)[0].strip() if "=" in ln and not ln.lstrip().startswith(("#", "[")) else None
                if k in seen: continue
                if k: seen.add(k)
                if ln.lstrip().startswith("["): seen = set()
                keep.append(ln)
            d = tomllib.loads("\n".join(keep))
        parts[(d["category"], d["name"])] = d
    return parts

COLS, LINES = 36, 9   # the profile's text box (arena.c draw_acr_text): 36 columns, 9 lines

def wrap(t, cols=COLS):   # as arena.c wrap_lines
    n, p = 0, t
    while p.strip():
        p = p.lstrip(" ")
        cut = len(p)
        if cut > cols:
            cut = cols
            while cut > 0 and p[cut] != " ": cut -= 1
            if cut == 0: cut = cols
        p = p[cut:]; n += 1
    return n

def main():
    text, root = sys.argv[1], sys.argv[2]
    global pictures
    here = os.path.dirname(os.path.abspath(__file__))
    import re
    src = open(os.path.join(here, "../../src/platform/sdl3/emblem.c"), encoding="utf-8").read()
    pictures = set(re.findall(r'\{ "([a-z]+)", *\{ "', src))
    parts = load(root)
    bad = 0
    acs = []
    cur = None
    league = "1"
    for line in open(text, encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line: continue
        k, v = (s.strip() for s in line.split("=", 1))
        if k == "league":
            league = v.split("|")[0].strip()
        elif k == "class":
            f = [s.strip() for s in v.split("|")]
            if len(f) != 4 or not all(s.isdigit() for s in f[1].split("/")): print("FAIL class line:", v); bad += 1
        elif k == "ac":
            cur = {"ac": v, "league": league}; acs.append(cur)
        elif cur is not None:
            cur[k] = v
    for a in acs:
        pilot, name, team = (s.strip() for s in a["ac"].split("|"))
        errs = []
        if len(pilot) > 19 or len(name) > 19: errs.append("name too long")
        if len(a.get("about", "")) > 199: errs.append("about %d chars" % len(a["about"]))
        if len(a.get("ties", "")) > 119: errs.append("ties %d chars" % len(a["ties"]))
        nl = wrap(a.get("about", "")) + (wrap("TIES: " + a["ties"]) if a.get("ties") else 0)
        if nl > LINES: errs.append("profile text %d lines (box holds %d)" % (nl, LINES))
        em = a.get("emblem", "").split()
        if len(em) != 6 or em[0] not in FRAMES or em[1] not in PATTERNS or em[2] not in pictures:
            errs.append("emblem: " + a.get("emblem", ""))
        names = [s.strip() for s in a["build"].split("|")]
        if len(names) != 11: errs.append("build needs 11 parts")
        p = {}
        for i, (slot, n) in enumerate(zip(SLOTS, names)):
            if n == "-": continue
            cat = slot
            d = parts.get((cat, n)) or (parts.get(("arms", n)) if slot == "arms" else None)
            if not d: errs.append("unknown %s %s" % (slot, n)); continue
            p[i] = d
        fit = lambda i, f: i in p and f in p[i].get("fit", [])
        if errs: print("FAIL", name, errs); bad += 1; continue
        cater = fit(3, "caterpillar")
        if not cater and 6 not in p: errs.append("no booster")
        if cater and 6 in p: errs.append("caterpillars take no booster")
        for b in (7, 8):
            if cater and fit(b, "radar"): errs.append("caterpillars take no radar")
            if fit(2, "no-back-weapons") and fit(b, "back-weapon"): errs.append("arms carry no back weapons")
            if fit(b, "two-slot") and (15 - b) in p: errs.append("two-slot weapon with the other back slot used")
        if fit(10, "heavy-hand") and fit(3, "no-heavy-hand"): errs.append("legs can't hold the heavy hand weapon")
        if fit(2, "arm-weapon") and (9 in p or 10 in p): errs.append("weapon arms take no hand weapon or blade")
        drain = p[3]["energy_drain"]
        weight = p[4]["weight"]
        for i in (1, 6, 0, 2, 9, 10, 7, 8, 5):
            if i in p:
                drain += p[i]["energy_drain"]; weight += p[i]["weight"]
        out = p[4]["output"]
        arm = p[2]["weight"] + (0 if fit(2, "arm-weapon") else sum(p[i]["weight"] for i in (9, 10) if i in p))
        if drain > out: errs.append("energy %d > %d" % (drain, out))
        if arm > p[1]["arm_load_limit"]: errs.append("arm load %d > %d" % (arm, p[1]["arm_load_limit"]))
        if weight > p[3]["carry_limit"]: errs.append("weight %d > %d" % (weight, p[3]["carry_limit"]))
        slots = 0
        for o in a.get("options", "").split():
            d = parts.get(("option", o))
            if not d: errs.append("unknown option " + o); continue
            slots += d["slots"]
        if slots > p[1]["option_slots"]: errs.append("options %d > %d slots" % (slots, p[1]["option_slots"]))
        if errs: print("FAIL", name, errs); bad += 1
        else: print("ok  ", name, "energy %d/%d weight %d/%d" % (drain, out, weight, p[3]["carry_limit"]))
    for lg in sorted({a["league"] for a in acs}):
        n = sum(a["league"] == lg for a in acs)
        if n > 49: print("FAIL league", lg, "has", n, "ACs (49 at most)"); bad += 1
    print(len(acs), "ACs,", bad, "failing")
    return 1 if bad else 0

sys.exit(main())

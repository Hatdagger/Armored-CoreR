#!/usr/bin/env python3
"""Random pad scripts through the emulated game and the sim.
usage: move_fuzz.py <ma-disc> <acr_gen1_trace> <motion dir> <count> [seed] [sets...]"""
import os, random, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import move_compare as compare  # noqa: E402
disc, simrun, mdir, count = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
seed = int(sys.argv[5]) if len(sys.argv) > 5 else 1
sets = [int(a) for a in sys.argv[6:]] or [0]
rng = random.Random(seed)

def script():
    parts, total = [f"{rng.randint(1, 4)}:"], 0
    while total < 160:
        n = rng.choice([1, 1, 2, 2, 3, 4, 5, 6, 8, 10, 14, 20, 30])
        keys = ""
        r = rng.random()
        if r < 0.35: keys += rng.choice("UD")
        r = rng.random()
        if r < 0.3: keys += rng.choice("lr")
        r = rng.random()
        if r < 0.3: keys += rng.choice("LR")
        if rng.random() < 0.4: keys += "X"
        parts.append(f"{n}:{keys}")
        total += n
    return ",".join(parts)

bad = 0
ticks = 0
for i in range(count):
    setn = rng.choice(sets)
    sc = script()
    e = compare.emu_trace(disc, sc, setn)
    s = compare.sim_trace(simrun, f"{mdir}/model-{setn:02d}.toml", sc)
    first = None
    for k, (a, b) in enumerate(zip(e, s)):
        if (a["dx"], a["dy"], a["dz"], a["yaw"]) != (b["dx"], b["dy"], b["dz"], b["yaw"]):
            first = k
            break
    ticks += len(e)
    if first is not None:
        bad += 1
        if bad <= 12:
            a, b = e[first], s[first]
            print(f"set {setn} tick {first}: game st={a['st']:02x} d=({a['dx']},{a['dy']},{a['dz']}) yaw {a['yaw']} | ours d=({b['dx']},{b['dy']},{b['dz']}) yaw {b['yaw']}\n   {sc}")
print(f"{count} random scripts ({ticks} ticks): {bad} with a difference")

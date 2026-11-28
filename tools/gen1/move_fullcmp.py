#!/usr/bin/env python3
"""The emulated game and the sim on the same script, tick against tick
(no lining up): the move made, the facing, and the speed while boosting or in the air.
usage: move_fullcmp.py <ma-disc> <acr_gen1_trace> <model.toml> <script> [set] [-v]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import move_compare as compare  # noqa: E402
args = [a for a in sys.argv[1:] if a != "-v"]
disc, simrun, model, script = args[:4]
setn = int(args[4]) if len(args) > 4 else 0
e, s = compare.emu_trace(disc, script, setn), compare.sim_trace(simrun, model, script)
bad = 0
field = 0
for k, (a, b) in enumerate(zip(e, s)):
    same_d = (a["dx"], a["dy"], a["dz"]) == (b["dx"], b["dy"], b["dz"]) and a["yaw"] == b["yaw"]
    fast = a["boost"] or a["air"] or b["boost"] or b["air"]
    same_v = not fast or (a["vx"], a["vy"], a["vz"]) == (b["vx"], b["vy"], b["vz"])
    if same_d and not same_v:
        field += 1          # only the speed field differs: the move made is the same
        if "-v" not in sys.argv:
            continue
    if not (same_d and same_v):
        bad += 1
    if not (same_d and same_v) and bad <= 14 or "-v" in sys.argv:
        print(f"{k:4d} game st={a['st']:02x} v=({a['vx']:6d},{a['vy']:6d},{a['vz']:6d}) d=({a['dx']:4d},{a['dy']:4d},{a['dz']:4d}) yaw {a['yaw']:4d} | "
              f"ours gb={b['st']} v=({b['vx']:6d},{b['vy']:6d},{b['vz']:6d}) d=({b['dx']:4d},{b['dy']:4d},{b['dz']:4d}) yaw {b['yaw']:4d}"
              + ("" if same_d and same_v else "  <--"))
print(f"{len(e)} ticks, {bad - (field if '-v' in sys.argv else 0)} differ" + (f" (+{field} speed field only)" if field else ""))

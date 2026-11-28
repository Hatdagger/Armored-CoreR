#!/usr/bin/env python3
"""Write the golden movement file: what the emulated game does with a made-up
animation set, script by script, tick by tick (dx dy dz yaw).
usage: move_golden.py <ma-disc dir> <set.toml> <scripts.txt> > golden.txt"""
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import move_compare as compare  # noqa: E402

disc, set_toml, scripts = sys.argv[1:4]
print("# What Master of Arena's own movement code does with made-up-set.toml (tools/gen1/move_golden.py).")
print("# Per script: its line, then per tick the move made (x y z, world units) and the facing (0-4095).")
for line in open(scripts):
    line = line.strip()
    if not line or line.startswith("#"):
        continue
    name, _, script = (p.strip() for p in line.partition("|"))
    print(f"script {script}  # {name}")
    for t in compare.emu_trace(disc, script, set_toml):
        print(t["dx"], t["dy"], t["dz"], t["yaw"])

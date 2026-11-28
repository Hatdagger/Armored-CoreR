#!/usr/bin/env python3
"""Local check: the game's movement code in the emulator against the engine's sim.

usage: move_compare.py <ma-disc> <acr_gen1_trace> <model.toml> <emu script> [sim script]
Both traces are lined up on the tick the ground boost starts and compared
tick by tick: speed, and the move made that tick.
"""
import os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_move as emu  # noqa: E402


def emu_trace(disc, script, setn=0):
    g = emu.Game(disc, setn)
    out, prev = [], g.state()
    for pad in emu.parse(script):
        g.tick(pad)
        s = g.state()
        out.append(dict(boost=0x30 <= s["state"] <= 0x38 and s["cls"] == 0xB0, air=s["cls"] == 0xC0,
                        vx=s["vx"], vy=s["vy"], vz=s["vz"], dx=s["x"] - prev["x"], dy=s["y"] - prev["y"],
                        dz=s["z"] - prev["z"], st=s["state"], yaw=s["yaw"]))
        prev = s
    return out


def sim_trace(simrun, model, script):
    out = []
    for line in subprocess.run([simrun, model, script], capture_output=True, text=True, check=True).stdout.splitlines():
        head, pos, vel, d, _ = line.split("|")
        f = dict(kv.split("=") for kv in head.split() if "=" in kv)
        vx, vy, vz = (int(v) for v in vel.split())
        dx, dy, dz = (int(v) for v in d.split())
        out.append(dict(boost=int(f["gb"]) != 0, air=int(f["st"]) == 2, vx=vx, vy=vy, vz=vz, dx=dx, dy=dy, dz=dz,
                        st=int(f["gb"]), yaw=int(pos.split()[3])))
    return out


def main():
    disc, simrun, model, es = sys.argv[1:5]
    ss = sys.argv[5] if len(sys.argv) > 5 else es
    e, s = emu_trace(disc, es), sim_trace(simrun, model, ss)
    ie = next(i for i, t in enumerate(e) if t["boost"])
    isim = next(i for i, t in enumerate(s) if t["boost"])
    n = min(len(e) - ie, len(s) - isim)
    bad = 0
    for k in range(n):
        a, b = e[ie + k], s[isim + k]
        same_v = (a["vx"], a["vz"]) == (b["vx"], b["vz"])
        same_d = (a["dx"], a["dz"]) == (b["dx"], b["dz"])
        same_s = a["boost"] == b["boost"] and a["air"] == b["air"]
        flag = "" if same_v and same_d and same_s else "  <-- " + ("" if same_v else "speed ") + ("" if same_d else "move ") + ("" if same_s else "state")
        if flag:
            bad += 1
        if flag or "-v" in sys.argv:
            print(f"+{k:3d} game st={a['st']:02x} v=({a['vx']:6d},{a['vy']:6d},{a['vz']:6d}) d=({a['dx']:4d},{a['dy']:4d},{a['dz']:4d}) | "
                  f"ours gb={b['st']} v=({b['vx']:6d},{b['vy']:6d},{b['vz']:6d}) d=({b['dx']:4d},{b['dy']:4d},{b['dz']:4d}){flag}")
    print(f"boost starts: game tick {ie}, ours tick {isim}; {n} ticks compared, {bad} differ")


if __name__ == "__main__":
    main()

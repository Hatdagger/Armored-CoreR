#!/usr/bin/env python3
"""Make acr_moa_jp_shifts.inc: where Master of Arena (USA) data sits on the
Japanese disc (SLPS-01855).

The Japanese disc carries the same data tables as the US one (part stats,
shot tables, the voice-length table...), byte for byte, but its program
code is different, so everything after the first changed routine has moved.
This finds the moves by matching: every 16-byte window of the US file that
occurs exactly once in the Japanese file gives a shift there; runs of the
same shift (at least 6 matches) become one range. Only offsets and shifts
are written, nothing from the discs themselves.

    python3 -I tools/acr_import/moa_jp_shifts.py <US unpacked dir> <JP unpacked dir> \
        <US SLUS_010.30> <JP SLPS_018.55> > tools/acr_import/acr_moa_jp_shifts.inc

The unpacked dirs are acr-import's <out>/unpacked (GG/COM/FDAT/NNN.bin)
or anything laid out the same way.
"""
import collections
import sys

WINDOW, STEP, MIN_RUN = 16, 4, 6
MODULES = (206, 207, 209)   # menu, missions engine, VS engine: the ones read at fixed places


def ranges(us, jp):
    seen = collections.defaultdict(list)
    for j in range(0, len(jp) - WINDOW + 1, 4):
        hit = seen[jp[j:j + WINDOW]]
        if len(hit) < 2:
            hit.append(j)
    runs = []
    for o in range(0, len(us) - WINDOW + 1, STEP):
        key = us[o:o + WINDOW]
        if key.count(key[:4]) == WINDOW // 4:   # zeros and other fill: matches anywhere
            continue
        hit = seen.get(key)
        if not hit or len(hit) != 1:
            continue
        d = hit[0] - o
        if runs and runs[-1][2] == d:
            runs[-1][1] = o + WINDOW
            runs[-1][3] += 1
        else:
            runs.append([o, o + WINDOW, d, 1])
    out = []
    for r in runs:
        if r[3] < MIN_RUN:
            continue
        if out and out[-1][2] == r[2]:
            out[-1][1] = r[1]
        else:
            out.append(r[:3])
    return out


def emit(name, rs):
    print(f"static const acr_moa_shift {name}[] = {{")
    for s, e, d in rs:
        print(f"    {{ 0x{s:06X}u, 0x{e:06X}u, {d:+d} }},")
    print("};")


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    us_dir, jp_dir, us_exe, jp_exe = sys.argv[1:]
    print("/* Made by tools/acr_import/moa_jp_shifts.py from the US (SLUS-01030) and Japanese")
    print(" * (SLPS-01855) Master of Arena discs: { US file offset from, to, JP shift }. */")
    for m in MODULES:
        a = open(f"{us_dir}/GG/COM/FDAT/{m:03d}.bin", "rb").read()
        b = open(f"{jp_dir}/GG/COM/FDAT/{m:03d}.bin", "rb").read()
        emit(f"k_jp_fdat{m}", ranges(a, b))
    emit("k_jp_exe", ranges(open(us_exe, "rb").read(), open(jp_exe, "rb").read()))


if __name__ == "__main__":
    main()

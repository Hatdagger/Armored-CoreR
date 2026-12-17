#!/usr/bin/env python3
"""Armored Core 2's lock-on markers, read from SLUS_200.14 (Gen 2 project).

The markers AC2 puts on a target in the sight (0x159080) are sprites from
small tables in the executable: six groups of pictures at 0x3C9710
(pointer, count; 0-2 by the weapon's lock kind, 3-5 added once locked),
the twelve numbered boxes of a missile lock at 0x3C9760, the distance's
offset per kind at 0x3C9740 and its digits at 0x3C9B20. Each picture is
0x50 bytes: RGBA (4 x i32), UV u0 v0 u1 v1 (texels x 16), XY x0 y0 and
x1 y1 (i32 pairs at +0x20 / +0x30: x in 1/16 pixels, y in 1/8, so pixels
of the 640 x 448 frame) and TEX0 (+0x40). The textures are file 10's
64 x 64 sheets (acr-import: hud/sight-a.png, sight-c.png).

    python3 -I tools/gen2/hud_sight.py SLUS_200.14            # readable
    python3 -I tools/gen2/hud_sight.py SLUS_200.14 --table    # the C tables in battle_hud_gen2.c

docs/research/gen2-hud.md has the rules round them.
"""
import argparse
import struct

SHEET = {0x9A405980: 0, 0x9A4059C0: 1, 0x9A405A00: 2}   # sight-a, sight-b, sight-c


class Elf:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        off, n = struct.unpack_from('<I', self.d, 0x1C)[0], struct.unpack_from('<H', self.d, 0x2C)[0]
        self.ph = [struct.unpack_from('<8I', self.d, off + 32 * i) for i in range(n)]

    def raw(self, a, n):
        for p in self.ph:
            if p[2] <= a < p[2] + p[4]:
                o = p[1] + a - p[2]
                return self.d[o:o + n]
        raise ValueError(hex(a))


def pic(e, a):
    b = e.raw(a, 0x50)
    uv = struct.unpack_from('<4i', b, 0x10)
    x0, y0 = struct.unpack_from('<2i', b, 0x20)
    x1, y1 = struct.unpack_from('<2i', b, 0x30)
    t = struct.unpack_from('<Q', b, 0x40)[0] & 0xFFFFFFFF
    return SHEET[t], uv, (x0 // 16, y0 // 8, x1 // 16, y1 // 8)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('elf')
    ap.add_argument('--table', action='store_true')
    a = ap.parse_args()
    e = Elf(a.elf)
    groups = [struct.unpack_from('<II', e.raw(0x3C9710 + 8 * g, 8)) for g in range(6)]
    pics, first = [], []
    for p, n in groups:
        first.append((len(pics), n))
        pics += [pic(e, p + 0x50 * i) for i in range(n)]
    boxes = [pic(e, 0x3C9760 + 0x50 * i) for i in range(12)]
    num = [struct.unpack_from('<2i', e.raw(0x3C9740 + 8 * k, 8)) for k in range(3)]
    digits = [struct.unpack_from('<4i', e.raw(0x3C9B20 + 0x20 * d, 16)) for d in range(10)]
    if not a.table:
        for g, (f, n) in enumerate(first):
            print('group', g, [pics[i] for i in range(f, f + n)])
        print('boxes', boxes)
        print('number at', [(x // 16, y // 8) for x, y in num])
        print('digits', digits)
        return
    row = lambda p: '{ %d, %d, %d, %d, %d, %d, %d, %d, %d }' % ((p[0],) + tuple(p[1]) + tuple(p[2]))
    print('static const g2_mk k_mk[] = {')
    for p in pics + boxes:
        print('    %s,' % row(p))
    print('};')
    print('static const struct { uint8_t first, count; } k_mk_group[6] = {')
    print('    ' + ', '.join('{ %d, %d }' % fc for fc in first))
    print('};')
    print('#define MK_BOXES %d' % len(pics))
    print('static const int8_t k_mk_num[3][2] = { %s };' % ', '.join('{ %d, %d }' % (x // 16, y // 8) for x, y in num))
    print('static const uint16_t k_mk_digit[10][2] = { %s };' %
          ', '.join('{ %d, %d }' % (d[0] // 16, d[1] // 16) for d in digits))


if __name__ == '__main__':
    main()

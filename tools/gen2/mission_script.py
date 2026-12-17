"""Gen 2: Armored Core 2's story missions as text (research; docs/research/gen2-missions.md).

Works on a split AC2DATA folder (split_bin.py), files NNNNN.bin with the data 0x8000 in.

    python mission_script.py <split> list               the 37 missions (file 2100)
    python mission_script.py <split> brief K            mission K's briefing text (file 2101 + K)
    python mission_script.py <split> radio MAP          the map's radio lines (+0x76D90)
    python mission_script.py <split> units MAP          its placements, with the unit kinds' AP and weapon rows (file 10)
    python mission_script.py <split> script MAP         its mission script, disassembled

MAP is the AC2DATA file (101-145); mission K's map is 100 + its list byte +0x22.
"""
import os, struct, sys

def read(split, fid, stitch=True):
    """File fid's data (0x8000 in), run into the next file there is."""
    p = os.path.join(split, '%05d.bin' % fid)
    d = open(p, 'rb').read()[0x8000:]
    if stitch:
        for k in range(fid + 1, fid + 40):
            q = os.path.join(split, '%05d.bin' % k)
            if os.path.exists(q):
                d += open(q, 'rb').read()[:0x8000]
                break
    return d

def cstr(b):
    return b.split(b'\0')[0].decode('latin1')

# ---- the list, briefings, radio, placements ----

def missions(split):
    d = read(split, 2100)
    out = []
    for k in range(64):
        r = d[k * 0x40:(k + 1) * 0x40]
        if len(r) < 0x40 or not r[0]: break
        name = r[:0x20].split(b'\0')[0]
        if not all(32 <= c < 127 for c in name): break
        step, b1, m, fixed = r[0x20:0x24]
        adv, rew = struct.unpack_from('<2I', r, 0x24)
        out.append(dict(k=k, name=name.decode(), step=step, b21=b1, map=100 + m, fixed=fixed, advance=adv, reward=rew))
    return out

def briefing(split, k):
    d = read(split, 2101 + k, stitch=False)
    return cstr(d[0x190:0x190 + 0x2000])

def radio(split, m):
    d = read(split, m)
    out = []
    for n in range(64):
        r = d[0x76D90 + n * 0x80:0x76D90 + (n + 1) * 0x80]
        if any(r): out.append((n, cstr(r)))
    return out

def unit_kinds(split):
    d = read(split, 10, stitch=False)
    off = struct.unpack_from('<I', d, 0x14)[0]
    return d[off:off + 0x10000]

def units(split, m):
    d = read(split, m)
    n = struct.unpack_from('<I', d, 0x14)[0]
    kinds = unit_kinds(split)
    out = []
    for k in range(n):
        a = 0x40290 + k * 0x80
        pos = struct.unpack_from('<3f', d, a)
        rot = struct.unpack_from('<3f', d, a + 0x10)
        sc = struct.unpack_from('<3f', d, a + 0x20)
        typ = struct.unpack_from('<I', d, a + 0x30)[0]
        kind = struct.unpack_from('<I', d, a + 0x48)[0]
        u = dict(k=k, pos=pos, yaw=rot[1], scale=sc[0], type=typ, kind=kind)
        if kind and kind < 128:
            r = kinds[kind * 0x200:(kind + 1) * 0x200]
            u['ap'] = struct.unpack_from('<I', r, 4)[0]
            u['weapons'] = [struct.unpack_from('<I', r, 0xB0 + 0x10 * w)[0] & 0xFFFF for w in range(4)]
        out.append(u)
    return out

# ---- the script ----

BASES = {1: 'g', 2: 'g', 3: 'g', 4: 'g', 5: 'flags', 8: 'units', 10: 'player', 11: 'm3eaf50', 13: 'm2b68f6'}
TYPES = {0: 's8', 1: 'u8', 2: 's16', 3: 'u16', 4: 's32', 6: 'f'}
CMP = ['==', '!=', '>', '<', '>=', '<=']
ARITH = ['+', '-', '*', '/', '%', '<<', '>>', '&', '|']
NAMES = {0x00: 'nop', 0x01: 'wait', 0x02: 'run', 0x18: 'say', 0x22: 'result', 0x23: 'music', 0x24: 'com',
         0x28: 'freeze_off', 0x38: 'music2', 0x7B: 'controls', 0x7F: 'player_at', 0xD2: 'camera', 0xD3: 'camera_move',
         0xD4: 'camera_move2', 0xD7: 'camera_player', 0xEA: 'wake_unit', 0xF3: 'mission_over', 0x105: 'effect_at'}

def operand(w0, w1):
    kind, base, typ = w0 & 0xFF, (w0 >> 8) & 0xFF, w0 >> 16
    if kind == 0:
        if typ == 6: return '%g' % struct.unpack('<f', struct.pack('<I', w1))[0]
        return str(w1 - (1 << 32) if w1 & 0x80000000 else w1)
    if kind == 1:
        name = BASES.get(base, 'base%d' % base)
        if name == 'units' and w1 >= 0: return 'unit[%d].%s[+%#x]' % (w1 // 0x180, TYPES.get(typ, typ), w1 % 0x180)
        return '%s.%s[%#x]' % (name, TYPES.get(typ, typ), w1)
    if kind == 2: return 'local.%s[%#x]' % (TYPES.get(typ, typ), w1)
    return 'k%d.%d.%d:%#x' % (kind, base, typ, w1)

def op_size(d, pc):
    w = struct.unpack_from('<I', d, pc)[0]
    op, lo = w >> 16, w & 0xFFFF
    if op in (0x190, 0x191, 0x194, 0x195, 0x197): return 4
    if op == 0x192: return 8 + (lo >> 8) * 20
    if op == 0x196: return 4 + lo * 4
    if op == 0x19D: return 8 + lo * 4
    return 4 + lo * 8

def script(split, m):
    d = read(split, m)
    size = struct.unpack_from('<I', d, 4)[0]
    p = d.find(struct.pack('<I', 0x01907FFF))
    if p < 0: return []
    out, pc = [], p
    while pc < p + size:
        w = struct.unpack_from('<I', d, pc)[0]
        op, lo = w >> 16, w & 0xFFFF
        n = op_size(d, pc)
        at = pc - p
        if op == 0x190: out.append(''); out.append('L%d:' % lo); pc += n; continue
        if op == 0x191: s = 'end'
        elif op == 0x194: s = '{'
        elif op == 0x195: s = '}'
        elif op == 0x197: s = 'goto %04x' % (at + 4 + (((lo ^ 0x8000) - 0x8000) * 4))
        elif op == 0x192:
            tests, q = [], pc + 8
            for _ in range(lo >> 8):
                x0, x1, c, y0, y1 = struct.unpack_from('<5I', d, q); q += 20
                tests.append('%s %s %s' % (operand(x0, x1), CMP[c] if c < 6 else '?%d' % c, operand(y0, y1)))
            jump = struct.unpack_from('<I', d, pc + 4)[0]
            s = 'if !(%s) goto %04x' % ((' && ' if lo & 0xFF else ' || ').join(tests), at + n + jump * 4)
        elif op == 0x196:
            q, e = pc + 4, pc + n
            x0, x1 = struct.unpack_from('<2I', d, q); q += 8
            rhs = []
            while q < e:
                y0, y1 = struct.unpack_from('<2I', d, q); q += 8
                rhs.append(operand(y0, y1))
                if q >= e: break
                o = struct.unpack_from('<I', d, q)[0]; q += 4
                if o & 0xFF == 0xFF: break
                rhs.append(ARITH[o >> 8] if (o >> 8) < 9 else '?%x' % o)
            s = '%s = %s' % (operand(x0, x1), ' '.join(rhs))
        else:
            args = [operand(*struct.unpack_from('<2I', d, pc + 4 + 8 * i)) for i in range(lo)]
            s = '%s(%s)' % (NAMES.get(op, 'op%02x' % op), ', '.join(args))
        out.append('%04x  %s' % (at, s))
        pc += n
    return out

def main():
    if len(sys.argv) < 3: print(__doc__); return
    split, what = sys.argv[1], sys.argv[2]
    arg = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    if what == 'list':
        for m in missions(split):
            print('%2d  %-28s map %d  step %2d  %d  fixed %d  advance %6d  reward %6d' %
                  (m['k'], m['name'], m['map'], m['step'], m['b21'], m['fixed'], m['advance'], m['reward']))
    elif what == 'brief':
        print(briefing(split, arg).replace('@/', '\n').replace('@*', '\n\n'))
    elif what == 'radio':
        for n, t in radio(split, arg): print('%2d  %s' % (n, t.replace('\n', ' / ')))
    elif what == 'units':
        for u in units(split, arg):
            x, y, z = u['pos']
            more = '  AP %d  weapons %s' % (u['ap'], u['weapons']) if 'ap' in u else ''
            print('%2d  type %#04x kind %#04x  at %7.1f %6.1f %7.1f  yaw %5.2f  scale %.2f%s' %
                  (u['k'], u['type'], u['kind'], x, y, z, u['yaw'], u['scale'], more))
    elif what == 'script':
        print('\n'.join(script(split, arg)))
    else:
        print(__doc__)

if __name__ == '__main__':
    main()

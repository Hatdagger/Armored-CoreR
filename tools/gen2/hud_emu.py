"""[Gen2] AC2's battle HUD, read from the game (docs/research/gen2-hud.md).

Runs SLUS_200.14's HUD piece draw routines (the table at 0x3C2AA0, 34 pieces of
64 bytes: +0 on, +8 draw function, +0x10 x, +0x14 y) in a MIPS emulator and
logs every GS primitive they send through the sprite helpers: 0x114800 sprite
(x, y, w, h, u, v, colour), 0x114A98 sprite with its own uv, 0x1144A0 quad
(screen x / y from the GS xyz: X / 16 - 0x6C0, (Y / 16 - 0x790) x 2; ST x 255),
0x1146D8 texture (TEX0 -> sheet A-D, E8 the radar scopes, F8 the speed dial),
0x114778 GS ALPHA. The EE's own instructions are patched to plain MIPS or
emulated (lq / sq, por, madd rd; VU0 macro ops are left out, so the radar's
compass stops there). Needs: pip install unicorn.

  python3 -I hud_emu.py SLUS_200.14 --maker 0 --els 1,18 u0+4=4000 u0+d80=0.5f
  python3 -I hud_emu.py SLUS_200.14 --table > table.inc
"""
import struct, sys
from unicorn import *
from unicorn.mips_const import *
import argparse
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument('elf', help='SLUS_200.14')
ap.add_argument('--maker', type=int, default=0, help="the head's maker byte (gp-0x4140): 0 Zio's design, 1 the others'")
ap.add_argument('--els', default=','.join(str(i) for i in range(34)), help='pieces to run (0-33)')
ap.add_argument('--table', action='store_true', help="print battle_hud_gen2.c's table of fixed pictures (both makers)")
ap.add_argument('state', nargs='*', help='unit / memory values, e.g. u0+4=4000 u0+d80=0.5f cam+14=-37.5f gp+4e1c=0')
args = ap.parse_args()
d = open(args.elf, 'rb').read()
GP = 0x445470; STACK = 0x1f00000; RET = 0x1040000
mu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS64 | UC_MODE_LITTLE_ENDIAN)
mu.ctl_set_cpu_model(UC_CPU_MIPS64_MIPS64R2_GENERIC)
mu.mem_map(0, 0x2000000)
mu.mem_map(0x70000000, 0x10000)  # scratchpad
mu.mem_map(0x10000000, 0x10000); mu.mem_map(0x12000000, 0x10000)
QW = {}; HI = [0] * 32
e_phoff = struct.unpack_from('<I', d, 0x1c)[0]; n = struct.unpack_from('<H', d, 0x2c)[0]
for i in range(n):
    t, off, va, pa, fs, ms, fl, al = struct.unpack_from('<8I', d, e_phoff + 32 * i)
    if t == 1 and va < 0x2000000:
        seg = bytearray(d[off:off + fs])
        if fl & 1:
            for o in range(0, len(seg) - 3, 4):
                w = struct.unpack_from('<I', seg, o)[0]
                if (w & 0xffe0003f) == 0x46000004 and (w >> 16) & 31 and not (w >> 11) & 31:
                    w = 0x46000004 | (((w >> 16) & 31) << 11) | (w & 0x7c0)
                elif (w & 0xfc0007ff) in (0x00000018, 0x70000018) and (w >> 11) & 31:
                    w = 0x70000002 | (w & 0x03fff800)
                elif (w >> 26) in (0x1e, 0x1f):
                    QW[va + o] = w
                    w = (w & 0x03ffffff) | ((0x37 if (w >> 26) == 0x1e else 0x3f) << 26)
                elif (w & 0xfc0007ff) == 0x700004a9:   # por rd, rs, rt
                    QW[va + o] = w
                    w = 0x00000025 | (w & 0x03fff800)
                elif (w & 0xfc0007ff) == 0x70000000 and (w >> 11) & 31:   # EE madd rd
                    QW[va + o] = w; w = 0
                elif (w >> 26) == 0x12:   # COP2 (VU0 macro): nop
                    QW[va + o] = w; w = 0
                else: continue
                struct.pack_into('<I', seg, o, w)
        mu.mem_write(va, bytes(seg))
LOG = []
bf = lambda u: struct.unpack('<f', struct.pack('<I', u & 0xffffffff))[0]
def r(reg): return mu.reg_read(reg)
def s32(v): v &= 0xffffffff; return v - (1 << 32) if v & 0x80000000 else v
def col(p):
    return tuple(struct.unpack('<4I', mu.mem_read(p & 0xffffffff, 16)))
def ret():
    mu.reg_write(UC_MIPS_REG_PC, r(UC_MIPS_REG_RA))
PRIM = {}
def prim(a):
    def deco(f): PRIM[a] = f; return f
    return deco
@prim(0x114800)
def _(caller):
    LOG.append(('spr', hex(caller), s32(r(UC_MIPS_REG_A0)), s32(r(UC_MIPS_REG_A1)), s32(r(UC_MIPS_REG_A2)), s32(r(UC_MIPS_REG_A3)),
                bf(r(UC_MIPS_REG_F12)), bf(r(UC_MIPS_REG_F13)), col(r(UC_MIPS_REG_T1))))
@prim(0x114a98)
def _(caller):
    LOG.append(('sprUV', hex(caller), s32(r(UC_MIPS_REG_A0)), s32(r(UC_MIPS_REG_A1)), s32(r(UC_MIPS_REG_A2)), s32(r(UC_MIPS_REG_A3)),
                bf(r(UC_MIPS_REG_F12)), bf(r(UC_MIPS_REG_F13)), bf(r(UC_MIPS_REG_F14)), bf(r(UC_MIPS_REG_F15)), col(r(UC_MIPS_REG_T1))))
@prim(0x114980)
def _(caller):
    LOG.append(('p114980', caller, s32(r(UC_MIPS_REG_A0)), s32(r(UC_MIPS_REG_A1)), s32(r(UC_MIPS_REG_A2)), s32(r(UC_MIPS_REG_A3)), hex(r(UC_MIPS_REG_T0)), hex(r(UC_MIPS_REG_T1))))
@prim(0x1144a0)
def _(caller):
    p = r(UC_MIPS_REG_A1) & 0xffffffff; st = r(UC_MIPS_REG_A3) & 0xffffffff
    X0, Y0 = struct.unpack('<2I', mu.mem_read(p, 8)); X1, Y1 = struct.unpack('<2I', mu.mem_read(p + 16, 8))
    f = struct.unpack('<4f', mu.mem_read(st, 16))
    v = r(UC_MIPS_REG_A2)
    names = {0x8007ec0622411180:'A',0x8007ec0622c11180:'B',0x8007ec0622411580:'C',0x8007ec0622c11580:'D'}
    x0 = X0 / 16 - 0x6c0; y0 = (Y0 / 16 - 0x790) * 2; x1 = X1 / 16 - 0x6c0; y1 = (Y1 / 16 - 0x790) * 2
    LOG.append(('quad', hex(caller), names.get(v, hex(v)), x0, y0, x1 - x0, y1 - y0, f[0] * 255, f[1] * 255, f[2] * 255, f[3] * 255, col(r(UC_MIPS_REG_A0))))
@prim(0x1146d8)
def _(caller):
    v = r(UC_MIPS_REG_A0)
    names = {0x8007ec0622411180:'A',0x8007ec0622c11180:'B',0x8007ec0622411580:'C',0x8007ec0622c11580:'D',0x8007e085e13139c0:'E8',0x8007ed05dd30b980:'F8'}
    LOG.append(('tex', hex(caller), names.get(v, hex(v))))
@prim(0x114778)
def _(caller):
    LOG.append(('alpha', hex(caller), r(UC_MIPS_REG_A0), r(UC_MIPS_REG_A1), r(UC_MIPS_REG_A2), r(UC_MIPS_REG_A3), r(UC_MIPS_REG_T0)))
SKIP = {0x10a980, 0x10aa50, 0x198770}   # DMA kick / wait, the sound call
CALLS = []
def hook(uc, addr, size, _):
    if addr in PRIM:
        PRIM[addr](r(UC_MIPS_REG_RA) - 8); ret(); return
    if addr in SKIP:
        CALLS.append(('skip', hex(addr), hex(r(UC_MIPS_REG_RA) - 8))); mu.reg_write(UC_MIPS_REG_V0, 0); ret()
mu.hook_add(UC_HOOK_CODE, hook, begin=0x100000, end=0x2a7000)
def run(fn, a0, setup=None, count=3000000):
    mu.reg_write(UC_MIPS_REG_GP, GP); mu.reg_write(UC_MIPS_REG_SP, STACK); mu.reg_write(UC_MIPS_REG_RA, RET)
    mu.reg_write(UC_MIPS_REG_A0, a0)
    try: mu.emu_start(fn, RET, count=count)
    except UcError as e: LOG.append(('ERR', hex(r(UC_MIPS_REG_PC)), str(e)))
    if r(UC_MIPS_REG_PC) != RET: LOG.append(('STOP', hex(r(UC_MIPS_REG_PC))))
def intr(uc, intno, _):
    pc = r(UC_MIPS_REG_PC)
    w = struct.unpack('<I', mu.mem_read(pc, 4))[0]
    if intno == 17: return
    if w == 0x0000000c:
        mu.reg_write(UC_MIPS_REG_PC, pc + 4); return
    LOG.append(('EXC', hex(pc), hex(w), intno)); uc.emu_stop()
mu.hook_add(UC_HOOK_INTR, intr)
TRACE = []
def tr(uc, addr, size, _):
    TRACE.append(addr)
    if len(TRACE) > 400: del TRACE[:200]
mu.hook_add(UC_HOOK_CODE, tr)

REGS = [getattr(__import__('unicorn.mips_const', fromlist=['x']), 'UC_MIPS_REG_%d' % i) for i in range(32)]
def qhook(uc, addr, size, _):
    w = QW.get(addr)
    if w is None: return
    op = w >> 26; rs = (w >> 21) & 31; rt = (w >> 16) & 31; rd = (w >> 11) & 31
    if op in (0x1e, 0x1f):
        imm = w & 0xffff; imm -= 0x10000 if imm & 0x8000 else 0
        a = ((r(REGS[rs]) + imm) & 0xffffffff) & ~15
        if op == 0x1e: HI[rt] = struct.unpack('<Q', mu.mem_read(a + 8, 8))[0] if rt else 0
        else: mu.mem_write(a + 8, struct.pack('<Q', HI[rt] if rt else 0))
    elif op == 0x1c and (w & 0x7ff) == 0 and rd:
        lo = r(UC_MIPS_REG_LO) & 0xffffffff
        def sx(v): v &= 0xffffffff; return v - (1 << 32) if v & 0x80000000 else v
        p = sx(lo) + sx(r(REGS[rs])) * sx(r(REGS[rt]))
        v = sx(p) & 0xffffffffffffffff
        mu.reg_write(UC_MIPS_REG_LO, v); mu.reg_write(REGS[rd], v)
    elif op == 0x1c and rd:
        HI[rd] = HI[rs] | HI[rt]
mu.hook_add(UC_HOOK_CODE, qhook)

GP_PTR = 0x1a00000
mu.mem_write(GP - 0x4130, struct.pack('<2I', 0x237, 0x47))
mu.mem_write(0x3c2988, struct.pack('<6Q', 0x8007ec0622411180, 0x8007ec0622c11180, 0x8007ec0622411580,
                                    0x8007ec0622c11580, 0x8007e085e13139c0, 0x8007ed05dd30b980))
UNIT = 0x2bb8f0   # unit n at + n x 0x38E0 (+4 AP x 4, +8 energy, +0xD80 speed, +0xA0 temperature ...)
for item in args.state:
    k, v = item.split('=')
    where, off = k.split('+'); off = int(off, 16)
    base = {'u0': UNIT, 'u1': UNIT + 0x38e0, 'gp': GP, 'abs': 0, 'cam': 0x2c2b00}[where]
    a = base - off if where == 'gp' else base + off
    if v.endswith('f'): mu.mem_write(a, struct.pack('<f', float(v[:-1])))
    elif v.endswith('b'): mu.mem_write(a, struct.pack('<B', int(v[:-1], 0)))
    elif v.endswith('h'): mu.mem_write(a, struct.pack('<H', int(v[:-1], 0)))
    else: mu.mem_write(a, struct.pack('<i', int(v, 0)))

def piece(i, maker):
    e = 0x3c2aa0 + 64 * i
    mu.mem_write(e, b'\x01')
    mu.mem_write(GP - 0x4140, struct.pack('<i', maker))
    fn = struct.unpack('<I', mu.mem_read(e + 8, 4))[0]
    LOG.clear()
    mu.mem_write(GP - 0x4124, struct.pack('<I', GP_PTR))
    run(fn, e)
    x, y = struct.unpack('<2i', mu.mem_read(e + 16, 8))
    return fn, x, y, list(LOG)

SHEET = {'A': 0, 'B': 1, 'C': 2, 'D': 3}
def fixed(log):
    """The piece's own pictures: not the font routines' (0x112ED8-0x1137A8) nor the bars' (0x114138)."""
    out = []; cur = 'A'
    for t in log:
        if t[0] == 'tex': cur = t[2]
        elif t[0] in ('spr', 'quad'):
            caller = int(t[1], 16)
            if 0x112ed8 <= caller < 0x1137a8 or caller == 0x114138: continue
            if t[0] == 'spr':
                _, _, x, y, w, h, u, v, c = t; tw, th = w, h; sh = cur
            else:
                _, _, sh, x, y, w, h, u, v, u1, v1, c = t
                tw, th = round(u1 - u), round(v1 - v); u, v = round(u), round(v)
                x, y, w, h = round(x), round(y), round(w), round(h)
            if sh in SHEET: out.append((SHEET[sh], int(u), int(v), int(tw), int(th), int(x), int(y), int(w), int(h)))
    return out

if args.table:
    ELS = [0, 1, 2, 3, 8, 18, 33]
    rows, idx = [], {}
    for m in (0, 1):
        for e in ELS:
            lst = fixed(piece(e, m)[3]); idx[(m, e)] = (len(rows), len(lst)); rows += lst
    print('/* Generated from SLUS_200.14 by tools/gen2/hud_emu.py --table (docs/research/gen2-hud.md):')
    print(' * the fixed pictures of each AC2 HUD element, for Zio heads [0] and the others [1].')
    print(' * sheet (0-3 = hud-a..d), u, v, texels w, h, then screen x, y, w, h (640 x 448). */')
    print('static const g2_spr k_spr[] = {')
    for r_ in rows: print('    { %d, %d, %d, %d, %d, %d, %d, %d, %d },' % r_)
    print('};')
    print('enum { %s };' % ', '.join('G2E_%d' % e for e in ELS))
    print('static const struct { uint16_t first, count; } k_el[2][%d] = {' % len(ELS))
    for m in (0, 1): print('    { ' + ', '.join('{ %d, %d }' % idx[(m, e)] for e in ELS) + ' },')
    print('};')
else:
    for i in [int(x) for x in args.els.split(',')]:
        fn, x, y, log = piece(i, args.maker)
        print('== elem %d fn %x base (%d,%d)' % (i, fn, x, y))
        for l in log: print('  ', l)

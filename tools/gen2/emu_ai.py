"""Check the C port of AC2's arena AI (src/gen2/acr_gen2_ai.c) against the game's own code,
run in a MIPS emulator.

Usage: cc -O2 tools/gen2/emu_ai_harness.c -lm -o g2ai
       python3 -I emu_ai.py SLUS_200.14 ./g2ai            (needs `pip install unicorn`)

Random cases through the AI's leaf routines in SLUS_200.14 and the same ones in the port:
the score shapes (0x130A18 / 0x130A80 / 0x130AF0), the stay bonus (0x130B78), the heading
(0x130D20), the 8-way move (0x130F48), the gun range score (0x137368), the behaviour scores
(0x135170 ..), the behaviour inits (0x135838, 0x1360C0, 0x136660), a weapon's AI set-up
(0x1386F0) and the button timers (0x1349D0, 0x134B00, 0x134C18, 0x134C80), the special moves' set-up and
plans (0x134290, 0x133A40 blade, 0x133E70 shield), the extensions (0x1347B0, then 70
frames of 0x134368 with its plans) and the missile and cannon firing (0x137790,
0x137A90, 0x137D68). The state, the
own AC and the target are fake blocks behind the game's pointers (gp-0x4C54, -0x4C50, -0x4C4C).

Floats are compared within a small tolerance: the PS2 FPU cuts results toward zero and the
port does not copy that.
"""
import struct, random, subprocess, sys, math
from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS64, UC_MODE_LITTLE_ENDIAN
from unicorn.mips_const import *
if len(sys.argv) < 3: sys.exit(__doc__)
d = open(sys.argv[1], 'rb').read()
GP = 0x445470; S = 0x1100000; U = 0x1110000; T = 0x1118000; PIL = 0x1120000; X = 0x1130000
STACK = 0x1f00000; STUB = 0x1030000; RET = 0x1040000
mu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS64 | UC_MODE_LITTLE_ENDIAN)
mu.ctl_set_cpu_model(UC_CPU_MIPS64_MIPS64R2_GENERIC)
mu.mem_map(0, 0x2000000)
code = bytearray(d[0x1000:0x1000 + 0x3412fc])
# The R5900's own encodings a standard MIPS core reads differently:
#  sqrt.s takes its operand from ft (a standard core reads fs); 3-operand mult / mult1
#  write rd (a standard core ignores it): use MIPS32 mul, which does.
for o in range(0x30000, 0x1a0000, 4):
    w = struct.unpack_from('<I', code, o)[0]
    if (w & 0xffe0003f) == 0x46000004 and (w >> 16) & 31 and not (w >> 11) & 31:
        w = 0x46000004 | (((w >> 16) & 31) << 11) | (w & 0x7c0)
    elif (w & 0xfc0007ff) in (0x00000018, 0x70000018) and (w >> 11) & 31:
        w = 0x70000002 | (w & 0x03fff800)
    else:
        continue
    struct.pack_into('<I', code, o, w)
mu.mem_write(0x100000, bytes(code))
mu.mem_write(0x29e158, struct.pack('<2I', 0x03e00008, 0))     # printf: return
# memset (0x29E048) stores 128 bits at a time, which unicorn can't run: a byte loop instead
mu.mem_write(0x29e048, struct.pack('<8I', 0x10C00005, 0, 0xA0850000, 0x24840001, 0x1000FFFB, 0x24C6FFFF, 0x03E00008, 0))
# 0x276940 (a vector a1 - a2 into a0) runs on VU0: the same in plain FPU code
_vs = []
for o in range(0, 16, 4):
    _vs += [0xC4000000 | 5 << 21 | 0 << 16 | o, 0xC4000000 | 6 << 21 | 1 << 16 | o, 0x46000001 | 1 << 16 | 0 << 11 | 0 << 6,
            0xE4000000 | 4 << 21 | 0 << 16 | o]
mu.mem_write(0x276940, struct.pack('<%dI' % (len(_vs) + 2), *_vs, 0x03E00008, 0))
# 0x130E00 (the free distance along a yaw: the stage's collision) returns the float at FREE
FREE = 0x1138000
mu.mem_write(0x130e00, struct.pack('<4I', 0x3C010114, 0xC4208000, 0x03E00008, 0))
mu.mem_write(STUB, struct.pack('<2I', 0x44C8F800, 0))          # ctc1 t0, $31: round to zero
mu.reg_write(UC_MIPS_REG_T0, 1); mu.emu_start(STUB, STUB + 4)
mu.mem_write(GP - 0x4c54, struct.pack('<3I', S, U, T))
mu.mem_write(GP - 0x4d44, struct.pack('<I', U))   # the unit whose turn rates the AI reads
fb = lambda f: struct.unpack('<I', struct.pack('<f', f))[0]
bf = lambda u: struct.unpack('<f', struct.pack('<I', u))[0]
f32 = lambda x: bf(fb(x))
def wf(a, f): mu.mem_write(a, struct.pack('<f', f))
def wi(a, v, fmt='<i'): mu.mem_write(a, struct.pack(fmt, v))
def rf(a): return struct.unpack('<f', mu.mem_read(a, 4))[0]
def call(addr, a=(), f=()):
    mu.reg_write(UC_MIPS_REG_GP, GP); mu.reg_write(UC_MIPS_REG_SP, STACK); mu.reg_write(UC_MIPS_REG_RA, RET)
    for r, v in zip((UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_A2, UC_MIPS_REG_A3), a): mu.reg_write(r, v)
    for r, v in zip((UC_MIPS_REG_F12, UC_MIPS_REG_F13, UC_MIPS_REG_F14, UC_MIPS_REG_F15), f): mu.reg_write(r, fb(v))
    mu.emu_start(addr, RET, count=2000000)
def f0(): return bf(mu.reg_read(UC_MIPS_REG_F0) & 0xffffffff)
def v0(): return mu.reg_read(UC_MIPS_REG_V0) & 0xffffffff
def clear():
    for a, n in ((S, 0x3100), (U, 0x1000), (T, 0x1000)): mu.mem_write(a, bytes(n))
R = random.Random(5)
cases = []; want = []
def add(c, w): cases.append(c); want.append(w)
H = lambda x: '%08x' % fb(x)

# ---- leaf maths
for i in range(600):
    k = i % 3; x = f32(R.uniform(-50, 250)); a = f32(R.uniform(-20, 200)); b = f32(R.choice([R.uniform(-60, 60), 0.0]))
    if k == 2 and b == 0: b = 1.0
    call((0x130a18, 0x130a80, 0x130af0)[k], f=(x, a, b)); add('shape %d %s %s %s' % (k, H(x), H(a), H(b)), H(f0()))
for i in range(200):
    f_ = R.randint(0, 900); l = R.randint(1, 900)
    call(0x130b78, a=(f_, l)); add('stay %d %d' % (f_, l), H(f0()))
for i in range(300):
    x = f32(R.choice([R.uniform(-100, 100), 0.0])); z = f32(R.choice([R.uniform(-100, 100), R.uniform(-100, 100), 0.0]))
    call(0x130d20, f=(x, z)); add('heading %s %s' % (H(x), H(z)), H(f0()))
for i in range(300):
    clear(); yaw = f32(R.uniform(-math.pi, math.pi)); h = f32(R.uniform(-math.pi, math.pi)); wf(U + 0x64, yaw)
    call(0x130f48, f=(h,)); add('movedir %s %s' % (H(yaw), H(h)), '%x' % struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0])
for i in range(300):
    clear(); dist = f32(R.uniform(0, 400)); rng = f32(R.uniform(50, 400)); wf(S + 0xcc, dist); wf(X + 0x20, rng)
    call(0x137368, a=(X,)); add('gun %s %s' % (H(dist), H(rng)), H(f0()))
for i in range(300):
    dl = R.choice([0, 0, 1, 2, 4, 9]); hd = R.choice([0, 1, 3, 6]); n = 40
    mu.mem_write(X, struct.pack('<2H', dl, hd) + bytes(0x2a))   # what 0x1349D0 does (its memset uses 128-bit stores)
    seq = []; got = []; b = 0
    for j in range(n):
        if R.random() < 0.25: b = R.choice([0, 0, 0x10, 0x20, 0x4000, 0x8000, 0x8000 | 0x4000])
        seq.append(b); call(0x134b00, a=(X, b)); call(0x134c80, a=(X,)); o = v0() & 0xffff
        call(0x131560, a=(X,)); got.append('%x.%d' % (o, 1 if v0() else 0))
    add('timer %d %d %d %s' % (dl, hd, n, ' '.join(map(str, seq))), ' '.join(got))

# ---- behaviour scores: (id, current) -> the game's routine (a0 = behaviour block, a1 = its numbers)
SCORE = {(2, 0): 0x135170, (3, 0): 0x135350, (4, 0): 0x135558, (5, 0): 0x135680, (6, 0): 0x1358f8,
         (7, 0): 0x1359e0, (7, 1): 0x135a90, (8, 0): 0x135c10, (8, 1): 0x135c88,
         (9, 0): 0x1362e0, (9, 1): 0x136360, (10, 0): 0x136758, (10, 1): 0x136800}
B = S + 0x130
for i in range(3000):
    (bid, cur), addr = R.choice(list(SCORE.items()))
    clear()
    u = lambda a, b: f32(R.uniform(a, b))
    sit = {}
    drift = [u(0, 1) for _ in range(4)]
    ft, ftp = u(-math.pi, math.pi), u(-1, 1); pref, dist = u(20, 200), u(0, 400)
    es, gd, d1 = u(0, 1), u(0, 400), u(-80, 80); ry, rp = u(-math.pi, math.pi), u(-1, 1)
    line = R.randint(0, 1); rt = u(50, 400); frames = R.choice([R.randint(0, 120), R.randint(121, 400)]); hp = u(-50, 0)
    leg = R.randint(0, 3); emax = R.choice([28000, 38000, 53000]); e = R.randint(0, emax)
    gy = u(-5, 5); y = f32(gy - R.choice([0.0, R.uniform(0, 30)])); st = R.choice([0, 1, 16]); air = R.randint(0, 1)
    am = R.randint(1, 500); a_ = R.randint(0, am); room = u(0, 100); ht = u(10, 30)
    tch = R.randint(0, 1); tst = R.choice([0, 0, 5, -3]); tgy = u(-5, 5); ty = f32(tgy - R.choice([0.0, R.uniform(0, 60)]))
    wt = u(0, 2); flag = R.choice([0, 0, 1]); step = R.randint(0, 3)
    fs = [u(0.05, 1.5), u(0.05, 1.5), u(0, 1), u(0.01, 0.5), u(0, 300), u(20, 200), u(-20, 60), u(0.05, 1.5)]
    for k in range(4): wf(S + 0x110 + 4 * k, drift[k])
    wf(S + 0x108, ft); wf(S + 0x10c, ftp); wf(S + 0xc8, pref); wf(S + 0xcc, dist); wf(S + 0xd0, es); wf(S + 0xd4, gd)
    wf(S + 0xe4, d1); wf(S + 0x100, ry); wf(S + 0x104, rp); wi(S + 0x280c, line); wf(S + 0x2808, rt); wi(S + 0x27ec, frames)
    wf(S + 0x44, hp)
    mu.mem_write(U + 0x7a0, bytes([leg])); wi(U + 0xb40, emax); wi(U + 8, e); wf(U + 0xac, gy); wf(U + 0x54, y)
    wi(U + 0xc, st, '<H'); wi(U + 0xe, air, '<H'); wi(U + 0x8b0 + 0x18, a_, '<H'); wi(U + 0x8b0 + 0x1a, am, '<H')
    wi(U + 0xb30, 1, '<B'); wf(U + 0xda8, room); wf(U + 0xc30, ht)
    wi(T + 0x10, 4 if tch else 0, '<H'); wi(T + 0xea, tst, '<h'); wf(T + 0x54, ty); wf(T + 0xac, tgy)
    wf(B + 0xc, wt); wi(B + 0xe4, flag); mu.mem_write(B + 2, bytes([step]))
    for k in range(8): wf(B + 0x50 + 4 * k, fs[k])
    mu.reg_write(UC_MIPS_REG_F20, fb(wt))
    call(addr, a=(B, B + 0x50))
    vals = drift + [ft, ftp, pref, dist, es, gd, d1, ry, rp]
    c = 'score %d %d ' % (bid, cur) + ' '.join(H(v) for v in drift + [ft, ftp, pref, dist, es, gd, d1, ry, rp])
    c += ' %d %s %d %s %d %d %d %s %s %d %d %d %d %s %s' % (line, H(rt), frames, H(hp), leg, emax, e, H(gy), H(y), st, air, a_, am, H(room), H(ht))
    c += ' %d %d %s %s %s %d %d ' % (tch, tst, H(ty), H(tgy), H(wt), flag, step) + ' '.join(H(v) for v in fs)
    add(c, H(f0()))

# ---- behaviour inits (a1 = the behaviour row, a2 = its numbers)
for i in range(600):
    bid = R.choice([6, 9, 10]); row = [R.randint(0, 255) for _ in range(0x40)]
    if R.random() < 0.3: row[1] = 0
    mu.mem_write(X, bytes(row)); mu.mem_write(X + 0x100, bytes(0x20))
    call({6: 0x135838, 9: 0x1360c0, 10: 0x136660}[bid], a=(0, X, X + 0x100))
    got = struct.unpack('<8f', mu.mem_read(X + 0x100, 0x20))
    add('binit %d %s' % (bid, ' '.join(map(str, row))), ' '.join(H(v) for v in got))

# ---- a weapon's AI set-up (0x1386F0: a0 = the weapon's AI block, a1 = its table, a2 = the slot)
STYLE = {0: 0, 0x137460: 1, 0x137790: 2, 0x137a90: 3, 0x137d68: 3, 0x1380e8: 4, 0x138210: 5, 0x1382c8: 6, 0x138380: 7, 0x1385a8: 8}
W = X + 0x200; PT = X + 0x1000
for i in range(1000):
    clear()
    typ = R.choice([0, 1, 2, 3, 4, 5, 6]); row = R.choice([R.randint(0, 0x73), R.randint(0x74, 0x7c)]); cls = R.randint(0, 3)
    rel = R.choice([0, R.randint(1, 120)]); rng = f32(R.uniform(50, 500))
    hd = [R.randint(0, 255) for _ in range(0x14)]
    for k in (0, 0xa, 0xb, 0xc, 0xd):
        if R.random() < 0.5: hd[k] = 0
    if hd[0] > 8: hd[0] = R.randint(0, 8)
    mu.mem_write(X, bytes(0x80)); wi(X, row); mu.mem_write(X + 4, bytes([cls])); mu.mem_write(X + 6, bytes([typ]))
    mu.mem_write(X + 0xb, bytes([rel])); wf(X + 0x20, rng)
    mu.mem_write(PT + 0x400, bytes(hd)); mu.mem_write(W, bytes(0xc0))
    call(0x1386f0, a=(W, PT, X))
    st = STYLE[struct.unpack('<I', mu.mem_read(W + 0xb8, 4))[0]]
    fl = struct.unpack('<8f', mu.mem_read(W, 0x20)); sh, lg = struct.unpack('<2H', mu.mem_read(W + 0x20, 4))
    c0, c1 = mu.mem_read(PT + 0x40c, 2)
    if st == 0: st = hd[0]   # style 0: the header asked for none
    add('wpn %d %d %d %d %s %s' % (row, cls, typ, rel, H(rng), ' '.join(map(str, hd))),
        '%d %s %s %s %s %s %s %s %d %d %d %d' % (st, H(fl[0]), H(fl[2]), H(fl[3]), H(fl[4]), H(fl[5]), H(fl[6]), H(fl[7]), sh, lg, c0, c1))

# ---- turning toward a heading (0x131370, which predicts the turn with 0x1315F0)
for i in range(2000):
    clear()
    u = lambda a, b: f32(R.uniform(a, b))
    yaw = u(-math.pi, math.pi); acc = u(0.0005, 0.004); mx = u(0.01, 0.04); ys = u(-mx, mx)
    st = R.choice([0, 0, 1, 3]); air = R.randint(0, 1); bear = u(-math.pi, math.pi)
    wnt = R.choice([bear, u(-math.pi, math.pi)]); z0 = u(0.01, 0.2); z1 = u(0.02, 0.5); hold = R.randint(0, 8); busy = R.randint(0, 1)
    wf(U + 0x64, yaw); wf(U + 0xa8, ys); wi(U + 0xc, st, '<H'); wi(U + 0xe, air, '<H'); wf(U + 0xb6c, acc); wf(U + 0xb70, mx)
    wf(S + 0xf4, bear); wf(S + 0x58, z0); wf(S + 0x5c, z1); wi(S + 0x2728 + 2, hold, '<H')
    if busy: wi(S + 0x2728 + 0xe, 1, '<H'); wi(S + 0x2728 + 0x10, 0x20, '<H')
    call(0x131370, f=(wnt,))
    add('turn %s %s %d %d %s %s %s %s %s %d %d %s' % (H(yaw), H(ys), st, air, H(acc), H(mx), H(bear), H(z0), H(z1), hold, busy, H(wnt)),
        '%x' % struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0])

# ---- tilting the view toward the target (0x1317E8; the turn zones are set wide so it never turns)
for i in range(1500):
    clear()
    u = lambda a, b: f32(R.uniform(a, b))
    yaw = u(-3, 3); pit = u(-0.6, 0.6); ps = u(-0.03, 0.03); bear = u(-3, 3); pto = u(-0.8, 0.8)
    rp = R.choice([f32(pto - pit), u(-0.8, 0.8)]); ry = f32(bear - yaw)
    wf(U + 0x64, yaw); wf(U + 0x30, pit); wf(U + 0x40, ps); wf(S + 0xf4, bear); wf(S + 0x100, ry); wf(S + 0xf0, pto); wf(S + 0x104, rp)
    wf(U + 0xb6c, 0.002); wf(U + 0xb70, 0.03); wf(S + 0x58, 9.0); wf(S + 0x5c, 9.0)
    call(0x1317e8)
    add('aim %s %s %s %s %s %s %s' % (H(yaw), H(pit), H(ps), H(bear), H(ry), H(pto), H(rp)), '%x' % struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0])

# ---- the special moves and extensions (0x134290, 0x133A40, 0x133E70, 0x1347B0, 0x134368)
STG = X + 0x8000; PART = X + 0x9000; ARMS = X + 0x9200; SHOT = X + 0x9400
mu.mem_write(GP - 0x4d0c, struct.pack('<I', STG))
REENT = struct.unpack('<I', mu.mem_read(0x430abc, 4))[0]
def seed(v): mu.mem_write(REENT + 0x58, struct.pack('<I', v))
FN = {0: 0, 0x133a40: 1, 0x133e70: 2}
EXTFN = {0: 0, 0x1343f8: 1, 0x134588: 2, 0x134590: 3, 0x1346e8: 3, 0x134738: 4, 0x1345e0: 5}
SB = S + 0x2630
def u8s(n): return [R.randint(0, 255) for _ in range(n)]
for i in range(600):
    clear()
    left = R.choice([0, 1, 2, 3, 7, 255]); arms = R.choice([0, 1, 2])
    raw = u8s(0x40)
    if R.random() < 0.4: raw[0] = 0
    if R.random() < 0.4: raw[0x20] = raw[0x21] = 0
    mu.mem_write(PIL + 0x1c40, bytes(raw))
    mu.mem_write(PART, bytes(0x100)); mu.mem_write(PART + 0x80, bytes([left if left != 255 else 0]))
    mu.mem_write(ARMS, bytes(0x100)); mu.mem_write(ARMS + 0x88, bytes([arms]))
    wi(U + 0x770, ARMS)
    call(0x134290, a=(S, 0 if left == 255 else PART, PIL))
    b = mu.mem_read(SB, 0x90)
    fl = struct.unpack_from('<12f', b, 0x14); ints = struct.unpack_from('<2i', b, 0x10)[0], struct.unpack_from('<i', b, 0x24)[0]
    q = struct.unpack_from('<i2fi', b, 0x40); fn = FN[struct.unpack_from('<I', b, 0x80)[0]]
    vals = [b[0], fn, ints[0], ints[1], struct.unpack_from('<i', b, 0x40)[0], struct.unpack_from('<i', b, 0x4c)[0]]
    fs = [struct.unpack_from('<f', b, o)[0] for o in (0x14, 0x18, 0x1c, 0x20, 0x28, 0x2c, 0x30, 0x34, 0x38, 0x44, 0x48)]
    add('spinit %d %d %s' % (left, arms, ' '.join(map(str, raw))), ' '.join(map(str, vals)) + ' ' + ' '.join(H(v) for v in fs))

def sit(u):
    """The sensing values and the AC fields the special moves read, random."""
    v = dict(line=R.randint(0, 1), e4=u(-8, 8), gd=u(0, 320), ry=u(-1.2, 1.2), es=u(0, 1), ft=u(-3, 3),
             arm=R.choice([0, 1, 2, 3]), st=R.choice([0, 0, 5, 8, 11, 13]), air=R.randint(0, 1),
             fl=R.choice([0, 0, 0x04000000]), busy=R.choice([0, 0, 0, 1]), up=R.randint(0, 1),
             pos=[u(-50, 50), u(-20, 0), u(-50, 50)], yaw=u(-3, 3), ht=u(5, 15), cov=[u(0, 1), u(0, 1)],
             tpos=[u(-50, 50), u(-20, 0), u(-50, 50)], tarm=R.choice([0, 0, 1, 2, 3]), tst=R.choice([0, 8, 11, 13]),
             shot=R.randint(0, 1), spos=[u(-60, 60), u(-30, 5), u(-60, 60)])
    return v
def put(v):
    wi(S + 0x280c, v['line']); wf(S + 0xe4, v['e4']); wf(S + 0xd4, v['gd']); wf(S + 0x100, v['ry']); wf(S + 0xd0, v['es'])
    wf(S + 0x108, v['ft'])
    mu.mem_write(U + 0xb32, bytes([v['arm']])); wi(U + 0xc, v['st'], '<H'); wi(U + 0xe, v['air'], '<H')
    wi(U + 0x7a0, v['fl'], '<I'); mu.mem_write(U + 0x19, bytes([v['up']]))
    for k in range(3): wf(U + 0x50 + 4 * k, v['pos'][k]); wf(T + 0x50 + 4 * k, v['tpos'][k]); wf(SHOT + 0x80 + 4 * k, v['spos'][k])
    wf(U + 0x64, v['yaw']); wf(U + 0xc30, v['ht']); wf(U + 0x87c, v['cov'][0]); wf(U + 0x880, v['cov'][1])
    mu.mem_write(T + 0xb32, bytes([v['tarm']])); wi(T + 0xc, v['tst'], '<H')
    wi(S + 0x3028, SHOT if v['shot'] else 0)
    if v['busy']: wi(S + 0x27b2 + 0xe, 1, '<H'); wi(S + 0x27b2 + 0x10, 0x2000, '<H')
def sit_txt(v):
    return ' '.join([str(v['line']), H(v['e4']), H(v['gd']), H(v['ry']), H(v['es']), H(v['ft']), str(v['arm']), str(v['st']),
                     str(v['air']), str(v['fl']), str(v['busy']), str(v['up'])] + [H(x) for x in v['pos']] +
                    [H(v['yaw']), H(v['ht']), H(v['cov'][0]), H(v['cov'][1])] + [H(x) for x in v['tpos']] +
                    [str(v['tarm']), str(v['tst']), str(v['shot'])] + [H(x) for x in v['spos']])
for i in range(3000):
    clear(); u = lambda a, b: f32(R.uniform(a, b)); v = sit(u); put(v)
    blade = R.random() < 0.6
    n0, n1 = R.randint(0, 6), R.randint(0, 6)
    pr = dict(f0=R.randint(0, 5), e0=u(0, 1), ang=u(0, 1), dmax0=u(0, 120), hmax0=u(0, 8), f1=R.randint(0, 5), e1=u(0, 1),
              dmin=u(0, 80), dmax1=u(50, 320), hmax1=u(0, 8), held=R.randint(0, 40), upf=u(0, 1), dnf=u(0, 1), hold=R.randint(0, 40))
    if blade:
        wi(SB + 8, n0); wi(SB + 0xc, n1); wi(SB + 0x10, pr['f0']); wf(SB + 0x14, pr['e0']); wf(SB + 0x18, pr['ang'])
        wf(SB + 0x1c, pr['dmax0']); wf(SB + 0x20, pr['hmax0']); wi(SB + 0x24, pr['f1']); wf(SB + 0x28, pr['e1'])
        wf(SB + 0x30, pr['dmin']); wf(SB + 0x34, pr['dmax1']); wf(SB + 0x38, pr['hmax1'])
        call(0x133a40, a=(SB, SB + 0x40))
        got = '%x %d %d' % (struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0], struct.unpack('<i', mu.mem_read(SB + 8, 4))[0],
                            struct.unpack('<i', mu.mem_read(SB + 0xc, 4))[0])
    else:
        wi(SB + 0x40, pr['held']); wf(SB + 0x44, pr['upf']); wf(SB + 0x48, pr['dnf']); wi(SB + 0x4c, pr['hold'])
        call(0x133e70, a=(SB, SB + 0x40))
        got = '%x %d' % (struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0], struct.unpack('<i', mu.mem_read(SB + 0x40, 4))[0])
    add('special %d %s %d %d ' % (1 if blade else 2, sit_txt(v), n0, n1) +
        ' '.join(str(pr[k]) if isinstance(pr[k], int) else H(pr[k]) for k in
                 ('f0', 'e0', 'ang', 'dmax0', 'hmax0', 'f1', 'e1', 'dmin', 'dmax1', 'hmax1', 'held', 'upf', 'dnf', 'hold')), got)

# the extensions: the set-up and 70 frames of the plan through the frame routine 0x134368
EB = S + 0x26c0
for i in range(800):
    clear(); u = lambda a, b: f32(R.uniform(a, b)); v = sit(u); put(v)
    kind = R.choice([0, 0, 1, 2, 3, 4, 7, 255])
    mu.mem_write(PART, bytes(0x100)); mu.mem_write(PART + 0x80, bytes([0 if kind == 255 else kind]))
    nw = R.randint(0, 3); rows = [R.choice([0x40, 0x44, 0x47, 0x47, 0x50]) for _ in range(nw)]
    cls = [R.choice([0, 1, 1]) for _ in range(nw)]; am = [R.choice([0, 0, 4, 20]) for _ in range(nw)]
    cur = R.randint(0, 3); ea = R.choice([0, 3, 10, 60]); on = R.randint(0, 1)
    mu.mem_write(T + 0xb30, bytes([nw])); mu.mem_write(T + 0x1c, bytes([cur]))
    for k in range(nw):
        wi(T + 0x8b0 + 0x80 * k, rows[k]); mu.mem_write(T + 0x8b4 + 0x80 * k, bytes([cls[k]])); wi(T + 0x8c8 + 0x80 * k, am[k], '<H')
    wi(U + 0xac8, ea, '<H'); mu.mem_write(U + 0x1860, bytes([on]))
    free = R.choice([f32(R.uniform(0, 100)), 1000.0]); wf(FREE, free)
    for k, o in enumerate((0, 8, 0x10, 0x18)): wf(STG + 0x170 + o, f32([R.uniform(0, 300), R.uniform(0, 300), R.uniform(-300, 0), R.uniform(-300, 0)][k]))
    area = struct.unpack('<4f', bytes(mu.mem_read(STG + 0x170, 4)) + bytes(mu.mem_read(STG + 0x178, 4)) + bytes(mu.mem_read(STG + 0x180, 4)) + bytes(mu.mem_read(STG + 0x188, 4)))
    call(0x1347b0, a=(S, 0 if kind == 255 else PART))
    seq = ['%d' % EXTFN[struct.unpack('<I', mu.mem_read(EB + 8, 4))[0]]]; on0 = on
    flips = sorted(R.sample(range(70), 3))
    for f in range(70):
        if f in flips: on ^= 1; mu.mem_write(U + 0x1860, bytes([on]))
        wi(S + 0xc, 0)
        call(0x134368, a=(S,))
        seq.append('%x.%d.%d' % (struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0], struct.unpack('<H', mu.mem_read(EB, 2))[0],
                                 struct.unpack('<i', mu.mem_read(EB + 4, 4))[0]))
    add('ext %d %s %d %s %s %s %d %d %d %s %s %s' % (kind, sit_txt(v), nw, ' '.join(map(str, rows)), ' '.join(map(str, cls)),
                                                 ' '.join(map(str, am)), cur, ea, on0, ' '.join(map(str, flips)), H(free),
                                                 ' '.join(H(a) for a in area)), ' '.join(seq))

# ---- missiles (0x137790) and back cannons (0x137A90, 0x137D68): a weapon block W, its table PT
W = X + 0x200; PT = X + 0x1000
for i in range(4000):
    clear(); u = lambda a, b: f32(R.uniform(a, b))
    style = R.choice([2, 2, 3, 3, 33])
    k = [R.randint(0, 6) for _ in range(4)]
    ts, lk, locks, busy, full = R.randint(0, 1), R.randint(0, 1), R.randint(0, 6), R.randint(0, 1), R.choice([0, 1, 2])
    row = R.choice([0x40, 0x44, 0x47, 0x53, 0x50]); ammo = R.choice([locks, R.randint(0, 20)])
    ml = R.choice([2, 4, 6]) if style == 2 else R.choice([0, 2, 4, 6])   # no 0 / 0 (the PS2 has no NaN)
    head = u(100, 300); line = R.randint(0, 1); tf = R.choice([0, 0x01000000]); lc = R.choice([u(0, 1), 0.0, 1.0])
    fc = R.choice([u(0, 1), 0.0]); rng = u(50, 400); dist = u(0, 450); ry = u(-1.2, 1.2); rp = u(-1.2, 1.2)
    st = R.choice([0, 0, 14]); flg = R.choice([0, 0, 1]); prev = R.choice([0, 0x8000])
    pos = [u(-60, 60), u(-5, 0), u(-60, 60)]; area = [u(0, 100), u(0, 100), u(-100, 0), u(-100, 0)]
    lf = R.randint(0, 20); hd = [R.randint(0, 30), R.randint(0, 40), R.randint(0, 40), R.randint(0, 400)]
    still = R.randint(0, 60); cone = [R.choice([0, 10, 30]), R.choice([0, 10, 30])]; sd = R.randint(1, 1 << 30)
    wi(U + 0x130, ts); wi(U + 0x13e, 2 if lk else 0, '<H'); wi(U + 0xfa, locks, '<H'); wi(U + 0xfc, busy, '<H'); wi(U + 0x13a, full, '<h')
    wf(U + 0xda8, head); wi(S + 0x280c, line); wi(T + 0x7a0, tf, '<I'); wi(U + 0xc, st, '<H'); wi(S + 0x27e0, flg); wi(S + 0x10, prev)
    wf(S + 0xcc, dist); wf(S + 0x100, ry); wf(S + 0x104, rp); wi(S + 0x303a, still, '<H')
    for j in range(3): wf(U + 0x50 + 4 * j, pos[j])
    for j, o in enumerate((0, 8, 0x10, 0x18)): wf(STG + 0x170 + o, area[j])
    mu.mem_write(X, bytes(0x80)); wi(X, row); wi(X + 0x18, ammo, '<H'); mu.mem_write(X + 0xc, bytes([ml])); wf(X + 0x20, rng)
    mu.mem_write(W, bytes(0xc0)); wf(W + 0x10, lc); wf(W + 0x14, fc); wi(W + 0x24, lf, '<H')
    for j in range(4): wi(W + 0x30 + 4 * j, k[j])
    mu.mem_write(PT + 0x400, bytes(0x20)); mu.mem_write(PT + 0x40c, bytes(cone))
    mu.mem_write(PT + 0x40f, bytes([hd[0], hd[1], hd[2]])); wi(PT + 0x412, hd[3], '<H')
    seed(sd)
    call({2: 0x137790, 3: 0x137a90, 33: 0x137d68}[style], a=(W, PT, X, W + 0x30))
    ret = 1 if v0() else 0
    got = '%x %d %s %d %d %d %d %d %d %d' % (struct.unpack('<I', mu.mem_read(S + 0xc, 4))[0], ret,
                                          H(struct.unpack('<f', mu.mem_read(W + 0x14, 4))[0]), *struct.unpack('<4i', mu.mem_read(W + 0x30, 16)),
                                          struct.unpack('<H', mu.mem_read(W + 0x24, 2))[0], *mu.mem_read(PT + 0x40c, 2))
    add('fire %d %s %d %d %d %d %d %d %d %d %d %s %d %d %s %s %s %s %s %s %s %d %d %d %s %s %d %s %d %d %d %d' % (
        style, ' '.join(map(str, k)), ts, lk, locks, busy, full, row, ammo, ml, line, H(head), tf, sd, H(lc), H(fc), H(rng), H(dist),
        H(ry), H(rp), ' '.join(H(x) for x in pos), st, flg, prev, ' '.join(H(a) for a in area), ' '.join(map(str, hd)), still,
        ' '.join(map(str, cone)), lf, 0, 0, 0), got)

out = subprocess.run([sys.argv[2]], input='\n'.join(cases) + '\n', capture_output=True, text=True).stdout.strip().split('\n')
def close(w, g):
    if w == g: return True
    a, b = w.split(), g.split()
    if len(a) != len(b): return False
    for p, q in zip(a, b):
        if p == q: continue
        if len(p) != 8 or len(q) != 8: return False
        x, y = bf(int(p, 16)), bf(int(q, 16))
        if not (abs(x - y) <= 1e-4 + 1e-4 * abs(x)): return False
    return True
bad = {}; tot = {}
for c, w, g in zip(cases, want, out):
    op = c.split()[0]; tot[op] = tot.get(op, 0) + 1
    if not close(w, g):
        bad[op] = bad.get(op, 0) + 1
        if bad[op] <= 4: print('DIFF', c[:160], '| game', w, '| port', g)
print("cases", tot, "differences", bad or 0)
print("presses: special", sum(1 for c, w in zip(cases, want) if c.startswith("special") and w.split()[0] != "0"),
      "extension frames", sum(sum(1 for t in w.split()[1:] if not t.startswith("0.")) for c, w in zip(cases, want) if c.startswith("ext")),
      "fire", sum(1 for c, w in zip(cases, want) if c.startswith("fire") and w.split()[0] != "0"))
print("results that are not 0: scores", sum(1 for c, w in zip(cases, want) if c.startswith("score") and w != "00000000"), "turns", sum(1 for c, w in zip(cases, want) if c.startswith("turn") and w != "0"))
sys.exit(1 if bad or len(out) != len(cases) else 0)

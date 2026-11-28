#!/usr/bin/env python3
"""Run Master of Arena's own two-legged movement code in a MIPS emulator.

The VS engine (FDAT.T entry 209) and the boot program are loaded from the
user's disc files; one AC stands on a flat floor and is driven by a pad
script. Per tick, as the game's driver (0x8007DAC8) does: the pad decider
(AC +0x5C), then the AC's movement handler (AC +0x54). The stage tests are
replaced by a flat floor, effects and sound by nothing, the energy routine
by its rules (gen1-movement.md).

usage: emu_move.py <ma-disc dir> <script> [--set N] [--trace]
       emu_move.py <ma-disc dir> --tables
script: comma-separated "<ticks>:<buttons>", buttons from U D L R (d-pad),
        l r (strafe), X (booster), e.g. "10:,20:U,30:UX,20:U,30:"
"""
import argparse
import math
import struct
import sys

from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN, UC_HOOK_BLOCK, UC_HOOK_CODE, UcError
from unicorn.mips_const import (UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_A2, UC_MIPS_REG_A3, UC_MIPS_REG_PC,
                                UC_MIPS_REG_RA, UC_MIPS_REG_SP, UC_MIPS_REG_V0)

MOD = 0x80050DD8
PB = 0x80045198          # player 1's block
CUR_PB = 0x8003EAA0      # pointer to the current player's block
AC = 0x801D4BC0          # player 1's AC object in VS
ANIM = 0x80180000        # where the animation set is put
STOP = 0x801F0000        # return address that ends a call
STACK = 0x801EFF00
PHYS = 0x1FFFFFFF

# Pad bits (any distinct bits do: the game reads them through the masks).
UP, DOWN, LEFT, RIGHT, SL, SR, BOOST = 0x0010, 0x0040, 0x0080, 0x0020, 0x0400, 0x0800, 0x4000
KEYS = {"U": UP, "D": DOWN, "L": LEFT, "R": RIGHT, "l": SL, "r": SR, "X": BOOST}

# Default AC, as the VS engine scales the compiled stats in (gen1-movement.md).
DEFAULT = dict(rise_accel=64, rise_max=5000, air_accel=448, air_max=3500, boost_accel=532, boost_max=5320,
               turn_accel=6, turn_max=38)


def sqrt0(a, table):
    if a & 0x80000000:
        lzc = 32 - (a ^ 0xFFFFFFFF).bit_length()      # the GTE counts leading ones of a negative
    else:
        lzc = 32 - a.bit_length()
    if lzc == 32:
        return 0
    even = lzc & ~1
    shift = (31 - even) >> 1
    if even - 24 >= 0:
        m = (a << (even - 24)) & 0xFFFFFFFF
    else:
        sa = a - (1 << 32) if a & 0x80000000 else a
        m = (sa >> (24 - even)) & 0xFFFFFFFF
    return ((table(m - 64) << shift) & 0xFFFFFFFF) >> 12


def t_entry(path, n):
    with open(path, "rb") as f:
        head = f.read(2048)
        count = struct.unpack_from("<H", head, 0)[0]
        idx = struct.unpack_from(f"<{count + 1}H", head, 2)
        f.seek(idx[n] * 2048)
        return f.read((idx[n + 1] - idx[n]) * 2048)


def build_set(path):
    """An animation set in the game's layout from a motion toml (the importer's
    motion/model-NN.toml, or a made-up one: tests/data/gen1_moves)."""
    anims, cur = {}, None
    with open(path) as f:
        for line in f:
            key, _, val = line.partition("=")
            key, val = key.strip(), val.strip()
            if key == "index":
                cur = anims.setdefault(int(val), dict(length=1, header=[0, 0], keys=[[1, 0, 0, 0]]))
            elif cur is not None and key == "length":
                cur["length"] = int(val)
            elif cur is not None and key in ("header", "keys"):
                cur[key] = eval(val, {"__builtins__": {}})     # a list of numbers
    count = max(anims) + 1
    recs, offs = b"", []
    for i in range(count):
        a = anims.get(i, dict(length=1, header=[0, 0], keys=[[1, 0, 0, 0]]))
        offs.append(2 * count + len(recs))
        recs += struct.pack("<4H", a["header"][0], a["header"][1], a["length"], len(a["keys"]))
        for k in a["keys"]:
            recs += struct.pack("<H3h", *k)
    body = struct.pack("<I4H", count, 400, 850, 2 * count + len(recs), 0) + struct.pack(f"<{count}H", *offs) + recs
    return struct.pack("<I", len(body) + 4) + body


class Game:
    def __init__(self, disc, anim_set=0, stats=None, trace=False):
        self.trace = trace
        self.calls = []
        self.floor = 0
        self.landed = None
        mu = self.mu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
        mu.mem_map(0, 0x200000)       # kseg0 0x80000000 is physical 0 in the emulator
        with open(f"{disc}/SLUS_010.30", "rb") as f:
            exe = f.read()
        mu.mem_write(struct.unpack_from("<I", exe, 0x18)[0] & PHYS, exe[0x800:])
        mu.mem_write(MOD & PHYS, t_entry(f"{disc}/GG/COM/FDAT.T", 209))
        pa = build_set(anim_set) if isinstance(anim_set, str) else t_entry(f"{disc}/GG/P{anim_set // 20}/PA{anim_set:02d}.T", 1)
        mu.mem_write(ANIM & PHYS, pa)
        # Stubs: address -> (name, return value or callable)
        self.stubs = {
            0x80078AB0: ("floor test", 0),
            0x80078C4C: ("wall test", self.wall_test),
            0x80078F3C: ("air move test", self.air_test),
            0x80079230: ("ground under", self.ground_under),
            0x8007C638: ("effect", 0), 0x8007C700: ("effect", 0),
            0x8007E698: ("boost fx", 0), 0x8007E540: ("boost fx", 0), 0x8007E514: ("boost fx off", 0),
            0x8002C0F4: ("rand", 0),
            0x80052D9C: ("sound", 0), 0x80052E70: ("sound", 0),
            0x80029954: ("ApplyMatrixSV", self.apply_matrix_sv),
            0x80028E74: ("SquareRoot0", self.square_root0),
        }
        mu.hook_add(UC_HOOK_CODE, self.on_code)
        self.blocks = []
        mu.hook_add(UC_HOOK_BLOCK, self.on_block)
        s = dict(DEFAULT)
        if stats:
            s.update(stats)
        self.w16(CUR_PB, 0)
        self.w32(CUR_PB, PB)
        for off, key in ((0x200, "rise_accel"), (0x202, "rise_max"), (0x204, "air_accel"), (0x206, "air_max"),
                         (0x208, "boost_accel"), (0x20A, "boost_max"), (0x20C, "turn_accel"), (0x20E, "turn_max")):
            self.w16(PB + off, s[key])
        for off, bit in ((0x28E, UP), (0x290, DOWN), (0x292, LEFT), (0x294, RIGHT), (0x298, BOOST),
                         (0x29E, SL), (0x2A2, SR)):
            self.w16(PB + off, bit)
        self.w16(PB + 0x2BC, 0xFFFF)
        self.w32(PB + 0x398, AC)
        # The AC object: what the object set-up (0x8007CE84 family) and the
        # match start (0x8008342C) leave in the fields the movement reads.
        self.w32(AC + 0x00, 1)
        self.w16(AC + 0x28, 100)
        self.w16(AC + 0x2A, 212)
        self.w16(AC + 0x72, 100)
        self.w16(AC + 0x74, 212)
        self.w16(AC + 0x2C, 0)
        self.w16(AC + 0x2E, 0x7FFF)
        self.w8(AC + 0x6D, 0xFF)
        self.w8(AC + 0x70, 2)
        self.w32(AC + 0x88, ANIM + 4)
        self.call(0x80085688, AC)        # two-legged handlers; runs the decider and the picker once

    # memory helpers
    def r8(self, a): return self.mu.mem_read(a & PHYS, 1)[0]
    def r16(self, a): return struct.unpack("<H", self.mu.mem_read(a & PHYS, 2))[0]
    def s16(self, a): return struct.unpack("<h", self.mu.mem_read(a & PHYS, 2))[0]
    def r32(self, a): return struct.unpack("<I", self.mu.mem_read(a & PHYS, 4))[0]
    def w8(self, a, v): self.mu.mem_write(a & PHYS, struct.pack("<B", v & 0xFF))
    def w16(self, a, v): self.mu.mem_write(a & PHYS, struct.pack("<H", v & 0xFFFF))
    def w32(self, a, v): self.mu.mem_write(a & PHYS, struct.pack("<I", v & 0xFFFFFFFF))

    def on_block(self, mu, addr, size, user):
        self.blocks.append(addr)
        if len(self.blocks) > 4000:
            del self.blocks[:2000]

    def on_code(self, mu, addr, size, user):
        st = self.stubs.get(addr)
        if st is None:
            return
        name, ret = st
        if callable(ret):
            ret = ret()
        if self.trace:
            self.calls.append(name)
        mu.reg_write(UC_MIPS_REG_V0, ret & 0xFFFFFFFF)
        mu.reg_write(UC_MIPS_REG_PC, mu.reg_read(UC_MIPS_REG_RA))

    def apply_matrix_sv(self):
        """libgte ApplyMatrixSV(m, v, out): the GTE's MVMVA, (m x v) >> 12, cut to 16 bits."""
        m, v, out = (self.mu.reg_read(r) for r in (UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_A2))
        vec = [self.s16(v + 2 * i) for i in range(3)]
        for row in range(3):
            acc = sum(self.s16(m + 2 * (row * 3 + col)) * vec[col] for col in range(3)) >> 12
            self.w16(out + 2 * row, max(-0x8000, min(0x7FFF, acc)))
        return out

    def square_root0(self):
        """libgte SquareRoot0(a): the GTE's leading-zero count picks one of 192
        table values (floor(sqrt((i + 64) << 18)), table at 0x800389A8)."""
        a = self.mu.reg_read(UC_MIPS_REG_A0) & 0xFFFFFFFF
        return sqrt0(a, lambda i: self.s16(0x800389A8 + 2 * i))

    # The stage, as a flat floor at y = self.floor (y is negative upward).
    def wall_test(self):
        """0x80078C4C(ac, pos, ?, move): the ground move leans down by a quarter
        of its length; the floor pushes that back out."""
        move = self.mu.reg_read(UC_MIPS_REG_A3)
        if self.s16(move + 2) > 0:
            self.w16(move + 2, 0)
            return 1
        return 0

    def air_test(self):
        """0x80078F3C(ac, pos, out, move): cut a move that would go through the floor."""
        pos = self.mu.reg_read(UC_MIPS_REG_A1)
        move = self.mu.reg_read(UC_MIPS_REG_A3)
        y, dy = self.s16(pos + 2), self.s16(move + 2)
        if y + dy >= self.floor and dy > 0:
            self.w16(move + 2, self.floor - y)
            return 1
        return 0

    def ground_under(self):
        pos = self.mu.reg_read(UC_MIPS_REG_A1)
        return 1 if self.s16(pos + 2) >= self.floor else 0

    def call(self, addr, a0=0, a1=0, a2=0, a3=0):
        mu = self.mu
        mu.reg_write(UC_MIPS_REG_SP, STACK)
        mu.reg_write(UC_MIPS_REG_RA, STOP)
        for r, v in ((UC_MIPS_REG_A0, a0), (UC_MIPS_REG_A1, a1), (UC_MIPS_REG_A2, a2), (UC_MIPS_REG_A3, a3)):
            mu.reg_write(r, v & 0xFFFFFFFF)
        try:
            mu.emu_start(addr, STOP, count=2_000_000)
        except UcError as e:
            tail = " ".join(f"{b:08x}" for b in self.blocks[-24:])
            raise RuntimeError(f"emulation stopped at {mu.reg_read(UC_MIPS_REG_PC):08x}: {e}\nlast blocks: {tail}") from e
        if mu.reg_read(UC_MIPS_REG_PC) != STOP:
            raise RuntimeError(f"call {addr:08x} did not return (pc {mu.reg_read(UC_MIPS_REG_PC):08x})")
        return mu.reg_read(UC_MIPS_REG_V0)

    def energy(self, pad):
        """The energy rules' part the movement depends on: only the booster lock
        (player block +0x18 bit 0) reaches the movement code; set by hand."""

    def tick(self, pad):
        self.w16(PB + 4, pad)
        self.w32(CUR_PB, PB)
        self.call(self.r32(AC + 0x5C), AC, 0)
        self.call(self.r32(AC + 0x54), AC)

    def state(self):
        return dict(x=self.s16(AC + 8), y=self.s16(AC + 0xA), z=self.s16(AC + 0xC), yaw=self.s16(AC + 0x12) & 4095,
                    vx=self.s16(AC + 0xD4), vy=self.s16(AC + 0xD6), vz=self.s16(AC + 0xD8),
                    state=self.r8(AC + 0x45), cls=self.r8(AC + 0x46), want=self.r8(AC + 0x4A),
                    anim=self.r8(AC + 0x6C), frame=self.s16(AC + 0x6C + 0xA), cnt=self.r8(AC + 0x6E),
                    ctr=self.s16(PB + 0xA), flags=self.r16(PB + 0x18), turn=self.s16(AC + 0x18))


def parse(script):
    out = []
    for part in script.split(","):
        n, _, keys = part.partition(":")
        pad = 0
        for k in keys:
            pad |= KEYS[k]
        out += [pad] * int(n)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("disc")
    ap.add_argument("script", nargs="?", default="")
    ap.add_argument("--tables", action="store_true", help="compare the sim's square root table with the disc's")
    ap.add_argument("--set", type=int, default=0)
    ap.add_argument("--trace", action="store_true")
    a = ap.parse_args()
    g = Game(a.disc, a.set, trace=a.trace)
    if a.tables:
        # src/gen1/acr_gen1_sqrt.inc is floor(sqrt((i + 64) << 18)); the disc's table is at 0x800389A8.
        disc_table = struct.unpack("<192H", bytes(g.mu.mem_read(0x800389A8 & PHYS, 384)))
        same = sum(1 for i in range(192) if disc_table[i] == math.isqrt((i + 64) << 18))
        print(f"square root table: {same}/192 entries match the formula")
        return
    prev = g.state()
    print("tick pad   state cls want anim frm cnt ctr flg |     x     y     z  yaw |    vx    vy    vz | dx dy dz")
    for i, pad in enumerate(parse(a.script)):
        g.tick(pad)
        s = g.state()
        keys = "".join(k for k, b in KEYS.items() if pad & b) or "-"
        print(f"{i:4d} {keys:5s} {s['state']:02x}    {s['cls']:02x}  {s['want']:02x}   {s['anim']:3d} {s['frame']:3d} {s['cnt']:3d} "
              f"{s['ctr']:3d} {s['flags']:3x} | {s['x']:5d} {s['y']:5d} {s['z']:5d} {s['yaw']:4d} | "
              f"{s['vx']:5d} {s['vy']:5d} {s['vz']:5d} | {s['x'] - prev['x']:3d} {s['y'] - prev['y']:3d} {s['z'] - prev['z']:3d}")
        prev = s


if __name__ == "__main__":
    main()

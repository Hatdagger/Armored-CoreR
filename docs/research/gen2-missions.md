# Gen 2: Armored Core 2's story missions (format notes)

What Armored Core 2 (USA, SLUS_200.14) keeps for its 37 story missions, read 2026-12-17 from the split disc files
and the game's code (`llvm-objdump -d --mcpu=mips3`). Tools: `tools/gen2/mission_script.py` (lists, briefings,
radio lines, placements and the mission script as text). What acr-import writes from it and how the game uses it:
the end of this page.

## Files

The AC2DATA.BIN files are read where the table puts them: a file's data starts **0x8000 in** (as `split_bin.py`
writes it) and can run into the next file (stitched as the stages are).

| File | What |
|---|---|
| 2100 | **The mission list**: 37 rows of 0x40 bytes (below), in the game's order: 0 Raven Test ... 36 Phobos |
| 2101 + k | Mission k's **briefing**: header, theatre labels, the text at **+0x190** (ASCII, NUL-ended), then the briefing map pictures |
| 101-145 | The **mission maps** (`map/m%03d`). Same stage format as the arena stages (`gen2-stages.md`) plus the mission blocks below. 138 and 139 are not on the disc |
| 10 | Game tables (`gen2-archive.md`). Its first directory entry is **the unit kinds** (below) |

### Mission list row (file 2100, 0x40 bytes a mission)

| Offset | What |
|---|---|
| +0x00 | Name, ASCII, 0x20 bytes ("Destroy Reserch Laboratory" is the disc's spelling) |
| +0x20 | u8: the step of the story it is offered from (0, 1, 1, 2, 3 ... 33; rising through the list) |
| +0x21 | u8: 0-5, not known (how long it stays offered?) |
| +0x22 | u8: **the map**: AC2DATA file 100 + this (Raven Test 0x19 = map 125: its radio lines are Strung's test) |
| +0x23 | u8: 1 on nine missions (Raven Test, Stop the Surface Weapon, Attack Research Team, Investigate Murakumo Dome, Underground Railway, Abort Missile Launch, Eliminate Leos Klein, Infiltrate STAI Battleship, Phobos): the story's fixed missions, by the list (not checked in code) |
| +0x24 | u32: **advance** (credits paid on accepting), 0 on most |
| +0x28 | u32: **reward on success** (MT Suppression 27,000; Eliminate Informer 30,000) |
| +0x2C | u32 0xFFFFFFFF; +0x30 four bytes, not known |

Row 5 (Destroy Reserch Laboratory, map 122) differs from the rest after +0x2C.

### Briefing (file 2101 + k)

- +0x00: u32 x 2 (not known), +0x14 on: theatre labels, 0x20 bytes each ("ZIO SATELLITE CITY", " wZIO CITY",
  "IDONIA OCEAN": the briefing map's names).
- +0x190: the text. Markup (the game's): `@/` line break, `@*` page break, `@x0` / `@x1` the advance and the reward,
  `@g0`-`@g2` and `@wN` (the briefing map's pictures and marker N), `@c1` ... `@c0` highlighted words. Page 1 is
  always "Requester: <name>", "Advance: @x0", "Upon Success: @x1"; the last "Theater of Operations", "Enemy
  Forces", "Objective".

## The mission map's own blocks (offsets from the stage's start)

A mission map is a stage (`gen2-stages.md`) whose fixed-size layout has more in it. The loader is SLUS `0x12A620`
(the map's buffer = the stage's start; pointer at gp-0x4D0C).

| Offset | What |
|---|---|
| +0x04 | u32: **the mission script's size** in bytes (0x5330 for Raven Test) |
| +0x14 | u32: **how many placements** (0 on the arena stages) |
| +0x130.. | Offsets of the trailing blocks (the sound bank `IECS` first) |
| +0x40290 | **Placements**, 0x80 bytes each (below) |
| +0x66290 | A visibility table (also on the arena stages) |
| +0x72290 | u16 per sound: the map's own sound list (`0x197EF8`, sound ids 2000-2999) |
| +0x76D90 | **Radio lines**: 0x80 bytes each, "Name:\ntext" (ASCII, `\n` line breaks), NUL-padded. The script says line n with `say(voice, n)` |

The script itself is in the trailing data: it starts with the word `0x01907FFF` (its first label, 32767) and is
**+0x04's bytes** long; the trailing blocks start just after it (aligned to 0x40).

### Placement (0x80 bytes)

| Offset | What |
|---|---|
| +0x00 | position x, y, z, 1 (floats, AC2 units, y down) |
| +0x10 | rotation x, y, z (radians; y = yaw, as the stage's nodes) |
| +0x20 | scale x, y, z (MTs 1.35) |
| +0x30 | u32: **the behaviour type** (the unit kind's +0x00; 0x1F MT, 0x24 a heavier MT, 0x34 an AC, ...) |
| +0x48 | u32: **the unit kind**: row of the unit-kind table (file 10). 0 = none (props, the player's markers) |

Placement k is **unit k** of the mission: its run-time struct is 0x180 bytes at `0x324D80 + 0x180 k`, made by
`0x161E68` / `0x161F70` when the mission starts (byte +0x5A bit 0x80 = destroyed; +0x07 = active). The script
reads and writes those structs directly. Each distinct placement type has a model and a collision block in the
map's model stream after the stage's own (`0x10A078`, `0x126D28`), as the stage's objects do.

Raven Test (map 125): 0 and 24 type 0x34 (no kind), 1 type 0x5A, **2-7 six MTs** (type 0x1F, kind 0x41), **8 the
leader** (type 0x24, kind 0x24), 9-23 small props (0x50 / 0x51).

### Unit kinds (file 10, directory entry 0; 128 rows of 0x200)

File 10's directory: u32 size, u32 count (10), then (u32 size, u32 offset) pairs 16 bytes apart from +0x10. Entry
0 (offset 0xB0, 0x10000 bytes) is loaded to gp-0x4D18 (`0x1021B0`); entry 3 is the weapon table
(`gen2-archive.md`, "Weapon stats").

| Offset | What |
|---|---|
| +0x00 | u16 behaviour type (= the placement's +0x30), u16 flags (0x40) |
| +0x04 | u32 **AP** (kind 0x41, Raven Test's MTs: 1,480; kind 0x24, the leader: 5,000) |
| +0x08 | floats 5.0, 15.0 / 14.0 (size?) |
| +0x44.. | floats (movement?), not decoded |
| +0xB0 | **weapons**, 4 x 0x10: u32 (low u16 = **weapon table row**, high bytes not known), 0, u16, u16, u32 |

Kind 0x41: rows 201 and 209. Kind 0x24: rows 218 and 241. Which code drives each behaviour type: the table at
`0x3CC098` (u32 per type, passed to `0x15FC10`); **not read yet**.

## The mission script

A small bytecode machine (`0x1A7FB0` .. `0x1AD9xx`). The script's base is the resource block's +0x14 (gp-0x4054).

- **Threads**: 16 of 0x98C bytes at `0x1D00260` (+0 the label it runs, +4 its pc, +0xC twelve command slots of
  0xC0). The fight starts thread 32767 (`0x15A6A8`); `run(label, 1)` starts another (`run(label, 0)` waits for it).
- **Words**: u32, high half the op, low half its size or argument.

| Op | Size | What |
|---|---|---|
| 0x190 | 4 | label (low half) |
| 0x191 | 4 | end of thread |
| 0x192 | 8 + 20 n | `if`: low byte 0 = any (OR) / 1 = all (AND), byte 1 = n tests; then u32 jump (words, from after the op) when false; each test = operand, u32 compare (0 ==, 1 !=, 2 >, 3 <, 4 >=, 5 <=), operand |
| 0x194 / 0x195 | 4 | `{` ... `}`: the commands between are issued in one frame; the thread then waits until they are done |
| 0x196 | 4 + 4 n | assignment: destination operand, then operand (op operand)* ended by 0xFF: ops (word's byte 1) 0 + 1 - 2 * 3 / 4 % 5 << 6 >> 7 & 8 &#124;; floats when the destination is a float |
| 0x197 | 4 | jump by the signed low half (words) |
| 0x193, 0x198-0x19C | 4 + 8 n | command (as below) |
| 0x19D | 8 + 4 n | not read |
| other | 4 + 8 n | **command** `op` with n operands: ops 0-99 the table at `0x3EB7B0`, 100-199 `0x3EB940`, 200+ `0x3EBAD0`. A command lives in a slot until its handler clears it (a wait counts down there) |

An **operand** is 8 bytes: word 0's low byte the kind, byte 1 a base, high half the type (0 s8, 1 u8, 2 s16, 3
u16, 4 s32, 6 float); word 1 the value or offset. Kind 0 = a constant; kind 1 = memory at `base[byte 1] +
offset` (the bases at `0x3EB6B0`: 1-4 the scripts' variables at `0x1D00060`, 5 the mission's flags at
`0x2B69D0`, 8 the units at `0x324D80`, 10 the player's unit at `0x2BB8F0`, 11 `0x3EAF50`, 13 `0x2B68F6`); kind 2
the thread's own variables (+0x90C). So the scripts read and write the units' structs as memory, which is why
they are translated by hand (below) rather than run.

Commands read so far (handler addresses in `tools/gen2/mission_script.py`):

| Op | What |
|---|---|
| 0x00 | nothing |
| 0x01 | `wait(frames)` |
| 0x02 | `run(label, detach)`: start a thread (detach 1) or start it and wait for it (0) |
| 0x06-0x0A, 0x10 | sounds (`0x197EF8` family: 3-D sounds, stops, moves) |
| 0x15 / 0x16 | move / turn a stage object a little every frame (lifts, doors) |
| 0x18 | `say(voice, line)`: radio line `line` of the map (above) |
| 0x22 | `result(n)`: the mission's outcome (battle byte +0x126; 3 = success; 5 and 6 also set +0x138) |
| 0x23, 0x38 | music |
| 0x24 | `com(n)`: the system's message n - 1 of `0x3E8B90` (1 "Combat system engaged") |
| 0x28 | byte `0x2B6901` = !n (units frozen during film?) |
| 0x7B | the player's controls on (1) / off (0) |
| 0x7F | put the player at x, y, z, yaw |
| 0xD2-0xD4, 0xD7 | the camera (from, to, frames; 0xD7 back to the player) |
| 0xE6 / 0xE7 | stage lights / animated textures (not read) |
| 0xEA | `0x171010(unit n)`: wakes mission unit n |
| 0xF3 | the mission is over (`0x15E238`) |
| 0x105 | puts an effect or prop at an offset from a stage object |

### Raven Test (mission 0, map 125), read from its script

1. Film (threads 2100 / 2200): the camera flies along the road while Strung says lines 0-5. The six MTs (units
   2-7) are held asleep.
2. Thread 4000 (after the film): controls on, "Combat system engaged", Strung's line 6; threads 4100 wake units
   2-7.
3. Thread 11000 counts units 2-7 destroyed (+0x5A bit 0x80); at 6 it starts 20000.
4. Thread 20000: a short film of **the leader** (unit 8, kind 0x24, 5,000 AP) coming down the lift; Strung's line
   9 "The leader is headed your way"; then 20600 wakes it.
5. Thread 30000: when unit 8 is destroyed, lines 10 and 11 ("Congratulations. From now on, you are a Raven.") and
   `result(3)`: success.
6. Thread 10000: if 12,000 frames (200 s) pass from the start of combat, line 8 ("So, are you just going to give up
   or what?").

Unit 1 (type and kind 0x5A, 14,600 AP, weapon rows 44, 68, 76, the only one of its kind) is probably Strung's AC,
there to watch; units 0 and 24 (type 0x34, no unit kind) are markers (not checked). The script never wakes or
checks unit 1: Strung only talks.

## What acr-import writes (2026-12-17, tools/acr_import/acr_missions_ac2.c)

Beside the arena's stages, in `<import>/gen2/ac2/`:

| File | What |
|---|---|
| `stages/<MAP>/` | the mission maps 101-145 (138, 139 are absent) as stages, exactly as the arena's (`acr_ac2_stage_export`); `name` the first mission flown there ("AC2 RAVEN TEST"), `kind = "mission"`, and `start_2` moved onto the first unit of the kind placed most (the enemies: the maps' own start 2 is empty on most) |
| `missions/missions.toml` | the list: `mission`, `name`, `map`, `step`, `fixed`, `advance`, `reward`, `briefing` |
| `missions/briefing-NN.txt` | the briefing as plain text: `@/` a line break, `@*` a line `@PAGE`, `@x0` / `@x1` the credits ("27,000"), the map markers and highlights dropped |
| `missions/<MAP>/radio.txt` | the radio lines, `N text`, the game's line breaks as ` / ` |
| `missions/<MAP>/units.toml` | every placement: `unit` (the script's unit index), `type`, `kind`, `at = [x, y, z, facing]` in the stage's frame (x mirrored, y down, 4,096 a turn), `scale`, the kind's `ap` and `weapons` (rows) |

The game (Gen 2 builds): MISSION > AC2 MISSIONS lists them (`src/platform/sdl3/gen2_missions.c`, parser
`src/gen2/acr_gen2_missions.c`), shows the briefing page by page, and on its last page flies the map as GEN 2 TEST
does (the Gen 2 pilot against GEN 2 TEST's opponent, which stands at `start_2`). Enemies, radio and each mission's
rules are the next steps.

## The missions' rules in ACR (2026-12-17, part 2)

`src/gen2/acr_gen2_mrules.c` holds the first four missions' rules, each read by hand from the map's script:

| Mission (map) | Enemies joined | Rule |
|---|---|---|
| Raven Test (125) | 2-7 (MTs), 8 (leader, asleep) | line 6 at the start; 2-7 down: line 9, the leader wakes 3 s later; 8 down: lines 10, 11, won. 12,000 frames in: line 8 |
| MT Suppression (118) | 0-9 | lines 0, 1 at frames 300, 750. Each 10 down (the script's counter at L87D0): lines 2 / 3 and the ten come back at L2202's / L2203's places (opEC = put unit n at x, y, z); 30 down wins |
| Eliminate Informer (137) | 0-5 (MTs), 6 (the employee's car) | lines 0-2 early; 6 down: line 3, won (L1618 .. result 3) |
| Defend the Bridge (108) | 0-9 | lines 0, 1; all ten down wins (L24F8 counts them, result 3) |

The player down loses. Stand-ins (to replace): the bodies are MoA map 16's MT (record 4) and heavy MT (record 5, for
AC2 units of 4,000 AP or more), with their Gen 1 brain and shot; MT Suppression's gates between Blocks are stage
objects the script moves (ops 0x15 / 0x16), not moved in ACR yet; the film parts are skipped. The bodies come from the map itself
where it has them (part 3, below).

## The units' own models (2026-12-17, part 3)

A mission map's model stream, after the stage's own objects (those its nodes place: one per distinct node id),
holds further models, each followed by its motion block (u32 count, `0x0011C200`, ...). The LAST T of them are
the map's unit models, one per placement type, in the order the placements first use the types (T = the number of
distinct types). Checked by drawing them: map 125's types 0x34, 0x5A, 0x1F, 0x24, 0x50, 0x51 = the lift (3 meshes),
Strung's AC (28), the MT (10), the leader's shoulder-gun MT (11) and two props; 137's 0x1F = the same MT and 0x53 =
the employee's car (3 meshes); 108's 0x27 = its walker (11). 118's last model is a ball of 1 mesh, not its MT: the
rule fails there (the MT is elsewhere, not found).

acr-import (`acr_ac2_stage_units`, called from `acr_missions_ac2.c`) writes each one of 4 or more meshes as a Gen 1
mission unit `units/A<map>_<type hex>` (`A125_1F`: skeleton.toml with one node, piece0.obj, unit.mtl, textures),
assembled in its rest pose, scaled by its first placement's `scale`, in Gen 1 model units (4 a world unit) and the game's x, -y, z (the unit drawer
mirrors x, so it lands in visual.obj's frame). The game draws that model in place of the stand-in MT for every
placement of the type (`demo_units_draw_look`), turned half a turn from the unit's facing (the placement's facing
is kept in the stage starts' convention, 2048 - yaw; the model needs -yaw). Motions (2026-12-17): right after each unit model sits its motion bank: u32 rows, a word (0x0011C200 in 125,
0 in 137, 0x400 in 108), row 1 a dummy, row m + 2 = motion m (u32 number, u32 offset from the bank). Each motion is
a clip in the ACs' format (docs gen2-archive.md "Motion"; a key's 2nd u16 is the frames to the next key). Node links
in the clip: +8 first child, +0xC next sibling (offsets from the clip). Mesh k hangs on node k + 2 (checked on all
four MTs: every mesh's place is that node's in motion 0, with node 1, the pelvis, lifted by one offset: the meshes
are stored straight-legged). The MTs (13-14 nodes, 28-31 motions): 0 stand, 1 idle, 2 walk forward (the root moves
20 units along -z in 50 frames: AC2 models face -z), 3 walk back (8.55 along +z, 60 frames), 4 / 5 sidesteps, 10
and 11 jumps or hits (not checked). acr-import writes the skeleton (node k + 2 draws piece k, the mesh around that
node) and anims.txt (motion m = anim m, sampled once a Gen 1 tick, root move left out, AC2's Rz Ry Rx angles turned
into Gen 1's Rx Ry Rz with z mirrored). The game plays 0 standing and 2 while the unit moves. Strung's AC (33 nodes,
28 meshes) does not fit the mesh k = node k + 2 rule and stays in its rest pose. Without a model (118, the car, older
imports) the stand-in is drawn. (`acr_ac2_stage_export`'s `unit-K.obj`, from PR #499, finds the 4+ mesh models a
different way and is not used by the game.)

## Not read yet

- Which unit motions AC2 plays when (beyond stand and walk), Strung's AC's mesh-to-node map, and map 118's MT model.
- The behaviour code of each unit type (MTs' movement and firing): table `0x3CC098`, init `0x15FC10`.
- The unit kind's floats (+0x08 .. +0x70) and the weapon entries' other fields.
- Mission list +0x21 and +0x30.
- How the mission's player start is chosen (the stage's start 1 for the maps checked).

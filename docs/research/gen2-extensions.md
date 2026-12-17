# Gen 2 extensions (AC2 shoulder extension parts)

Traced in SLUS_200.14 (`llvm-objdump -d --mcpu=mips3`), 2026-12-17. Ported in `src/gen2/acr_gen2_move.c`
(on / off, boosters), `src/gen1/acr_gen1_battle.c` (relation missiles, interceptors), glue
`src/gen2/acr_gen2_ext.[ch]`, importer `tools/acr_import/acr_models_ac2.c`. All behind `ACR_GEN2`.

## The parts (AC2DATA.BIN F 3600-3607)

| F | Part | Kind (w7 low) | Record | Weapon (file 10 row, w11 of the part) |
|---|---|---|---|---|
| 3600 | BEX-BB210 | 0 back booster | w8 18000 power, w9 5700 energy, w10 0x140A | - |
| 3601 | BEX-BD150 | 1 dive booster | w8 16000, w9 4920, w10 0x1406 | - |
| 3602 | BEX-BRM-04 | 2 relation missile | - | ammo 20, reload 60, attack 780; 2 launch points |
| 3603 | BEX-BRM-02 | 2 relation missile | - | ammo 20, reload 60, attack 462; 4 launch points |
| 3604 | EEX-AM45 | 3 interceptor | w12 7728, w13 64, w14 200 | ammo 40, reload 5 |
| 3605 | ZEX-RS/HOUND | 3 | w12 6206, w13 50, w14 230 | ammo 40 |
| 3606 | BEX-BAMS-287 | 3 | w12 5190, w13 32, w14 250 | ammo 50 |
| 3607 | ZEX-AL/REX | 3 | w12 8230, w13 50, w14 100 | ammo 40, 2200 energy a shot (anti laser) |

Launch points = markers in the pod models (B 761+k right pod, B 801+k left pod, mirrored). The BRM-02's model (B 764)
has two markers a pod, the BRM-04's (B 763) one: so the "02" fires four weaker missiles, the "04" two strong ones,
going by the files as they are.

## Unit state (unit +0x1860)

+0 on, +1 kind, +2 launch points, +8 step, +0xA count, +0x10 side toggle, +0x20 + 0x50 k launch points,
+0x160 on-hook, +0x164 after-unfold handler, +0x168 off-hook, +0x16C current handler. Init `0x142260`; kind table
`0x3C8008`: 0, 1 -> `0x142680` (boosters), 2 -> `0x1428C8` (relation), 3, 4 -> `0x142A60` (interceptor).

Per frame `0x1423C0` (from `0x139098`, before the state step `0x13F8D8`, when the unit has an extension part,
unit +0x78C): the extension button pressed this frame (unit +0xB8 & mask +0x748, L3 by default) toggles it. Off ->
`0x142470`: the on-hook, or the default unfold (`0x1425B8`), then on = 1. On -> `0x1424C8`: the off-hook. Then the
current handler runs; the count goes up by one if the handler left the step and count alone. `0x142520` sets a
handler and zeroes step and count.

## Boosters (kinds 0, 1)

- On-hook `0x142740` pays the energy (`0x13EC60`: not while the bar charges, energy >= cost; cost = w9) and goes
  straight to `0x1427B8`. Off-hook `0x1428C0` returns 0: a burn can't be cut short.
- `0x1427B8`: step 0: acceleration = kick, sound 0x32; else acceleration = count <= thrust ? accel : 0. Flags +0x16
  |= 0x40 (the flame). Back booster: `0x140BB8(unit, direction 5 = back, accel, max = kick)`; dive booster:
  `0x140E58` (the fall, y down: it pushes the AC down). Over when end < count -> `0x142738` sets on = 0.
- Set-up `0x146640`: p = w8 / standard boost power (14800; AA 15000); accel = p x 0.4 (block +0xE8), kick = p x 1.8
  (+0xEC); w10 low byte = thrust frames, high byte = end frame.

## Relation missiles (kind 2)

After the unfold, handler `0x142900` (step 0) arms unit +0xD54 = `0x142958`, which the AC's own missile launch
(`0x149480`) calls: for each launch point the next lock's target, a round from slot 4 (unit +0xAB0, `0x147FD0`),
one missile. Then +0xD54 = 0 and handler `0x142928` waits until the reload byte (slot +0xB) < count, back to
`0x142900`. Off-hook `0x1428E8` disarms.

ACR: `gen2_relation()` in the battle, after a missile volley of the AC's own: one missile a launch point (both
shoulders, fanned), flying as the AC's missile does, at the extension's attack (`shot.gen2_rel`).

## Interceptors (kinds 3, 4)

Handler `0x142A98` (step 0) arms unit +0xD58 = `0x142AC8`. `0x1396B8` each frame looks over the threat list
(unit +0x3800, 16 entries, filled by message 1 through `0x13E020` / `0x13E088`; the core's anti-missile uses the
same list):
- d = missile - AC, its y + height x 0.5 (the AC's middle); the SQUARED distance (metres) against float(w14)
  (+0x830). Elsewhere the game takes the root of this value, so w14 is a squared range (about 10-16 m).
- |yaw to it - the AC's yaw| <= w13 degrees (+0x834).
- taken if rand % 100 < w12 low byte (+0x838), or every second look regardless (+0xC97 & 1; +0xC97 counts).
- `0x142AC8`: a round (energy weapons pay slot +0x1C from the bar first), toggles the side, then `0x1399E8`:
  rand % 100 < w12 high byte: a wild shot (a few degrees off), the look goes on; else the missile is shot down and
  the frame's looks end.
Off-hook `0x142A80` disarms.

ACR: `gen2_ext_tick()` in the battle, per AC2 frame; every enemy missile in the air stands in for the threat list.
The shot is drawn with the core interceptor's line (`intercept_*`). REX (kind 3 with energy a shot) does the same
and pays 2200 from the AC2 bar a shot: taken as is, as its code path is the same.

## The AI (`0x134368`)

See gen2-arena-ai.md "Extension": back booster in a blade fight, relation missiles and interceptors switched on
from frame 61. `acr_gen2_ai_link.c` hands the AI's L3 presses to the link (`ext_press`).

## Controls

Player (GEN 2 PILOT): L3 (AC2's default); with DUAL ANALOG (L3 is OVER BOOST there) Y; keyboard Z. The HUD shows
the extension bottom right: its type, rounds left and BOOST / READY / NO EN / ON / OFF / RELOAD / EMPTY.

## Where the pods sit (2026-12-17, second pass)

- Models: extension k (1-8, F 3599 + k) = right pod B 760 + k, left pod B 800 + k, motion banks B 780 + k / 820 + k
  (loader `0x1B1F18`). Pod instances: unit +0xC58 (left), +0xC5C (right), cleared when unit +0x75E (the extension
  part) is 0 (`0x141368`).
- Markers in AC2 models are one-triangle strips with no texture whose vertex colour alpha is 255; their id is the
  colour's red. `0x123DA0` looks one up by id. `0x13E3D8` sets the AC's attach points: unit +0xDB0 + 0x50 k from
  markers 0, 2 (back units), 4, 6 (extension pods, left and right), 8, ... of the whole AC.
- Markers 4 and 6 are on the ARMS (e.g. EAN-CEX, B 354: +-1.40 m off the shoulder mesh). `0x13A278` draws the pod
  at that point each frame. acr-import now puts the pods there (`ext_mount`).
- Arms without them (B 351, 352, 355, 362, 372): `0x13E278` falls back to the AC's root node with no offset. Arena
  Ravens carry extensions on 362 and 372; acr-import keeps a stand-in beside the back mounts for those.
- The relation pods' launch points are the pod's markers 12 and 13 (`0x142350` with 12.0, 13.0).

## The open motion

`0x1425B8` plays the pod's motion 1 with a 10-frame blend and waits for it (`0x128330`); `0x142618` plays motion 2 on
the way off. In the disc's banks only BRM-02 (B 784 / 824) and AM45 (785 / 825) have motions, and they are one-frame
still poses; the rest have none. So opening is effectively instant, as ported.

## Booster flame

ACR draws a plume out of each pod while a booster burns (fx_set_ext_flame): forward for the back booster, up for
the dive booster. AC2's own flame effect and sound 0x32 are not decoded yet.

## Not done

- Sound 0x32 and AC2's own flame look.
- EXTENSION TP (which arms can carry which extension) is still not decoded (gen2-garage.md); the arms without
  markers 4 / 6 above may be part of the answer.
- Online VERSUS (acr_gen2_vs): no extensions yet; the extension button isn't sent between PCs, so the pods stay
  off there.

# Gen 2 research scripts

Python 3 scripts used to take apart the Armored Core 2 data archive. Notes: `docs/research/gen2-archive.md`.
These are research tools. The real importer is `tools/acr_import`.

Input: AC2DATA.BIN split into one file per ID, named `NNNNN.bin` (5-digit file ID), in group folders under `$AC2_DATA` (default `data/ac2`), e.g. `data/ac2/AC2_B_0301-0828/00351.bin`.
Needs numpy and Pillow, plus matplotlib for `render.py`. `weapons.py` also needs the A block (file 00010.bin) under `$AC2_DATA/AC2_A_0001-0190/`.

| Script | What it does |
|---|---|
| `stitch.py LO HI` | Joins IDs LO..HI into one stream (parts overlap by 32 KB) and lists every model header found |
| `model.py FILE` | Loads a part model (mesh positions, strips, vertex counts) |
| `vif.py FILE OFFSET` | Walks a PS2 DMA/VIF chain and lists UNPACK blocks |
| `render.py OUT.png ID...` | Contact sheet of parts (negative number = Nth model from the stitched B block) |
| `tex.py OUTDIR ID...` | Decodes TEX0 textures to PNG |
| `slots.py ID...` | Shows what each 32 KB slot of a file holds |
| `findhdr.py FILE...` | Finds model headers inside files |
| `weapons.py OUT.json` | Weapon stats (attack, ammo, reload, heat…) from file 10, joined to part names |
| `textured.py OUT.png CAT N` | Loads an in-game part with its per-strip textures and renders it (CAT = core, head, arms, legs, booster, rweapon, lweapon, back) |
| `gltf.py OUT.glb [cat=N ...]` | Exports an assembled, textured AC as binary glTF (default = PR #64 test AC) |
| `effects.py SLUS_200.14 [SLUS_202.49] [--weapons W.json --parts P.json]` | Weapon-effect tuning values from the ELF (impact/stagger, heat, cooling, recoil, damage rates) and per-weapon/per-part results |
| `movement.py SLUS_200.14 [SLUS_202.49] [--parts P.json --build ...] / --walk B_FOLDER` | Movement tuning values from the ELF (AA side by side), one build's compiled speeds / turning / energy with km/h, the walk table for the 72 motion sets, and the C test vectors (`--vectors`). Notes: `docs/research/gen2-movement.md` |
| `emu_compile.py SLUS_200.14 P.json` | Runs the game's own AC compile code in a MIPS emulator (needs `unicorn`) on real part records and checks `movement.py` against it bit for bit |
| `emu_move.py SLUS_200.14 HARNESS` | Random cases through the game's own turn / brake / speed-limit / fall / rise / direction / energy routines (emulated) and the C port's (`emu_move_harness.c`), compared bit for bit |
| `emu_ai.py SLUS_200.14 HARNESS` | Random cases through the arena AI's routines in the game (emulated) and in `src/gen2/acr_gen2_ai.c` (`emu_ai_harness.c`): score shapes, heading, 8-way move, behaviour scores and inits, a weapon's AI set-up, button timers, turning and aiming |
| `hud_emu.py SLUS_200.14 [--maker N] [--els 0,1] [u0+4=4000 ...] / --table` | Runs the battle HUD's 34 piece draw routines (table 0x3C2AA0) in a MIPS emulator (needs `unicorn`) and logs every sprite, quad, texture and blend they send; `--table` prints `battle_hud_gen2.c`'s table of fixed pictures. Notes: `docs/research/gen2-hud.md` |
| `hud_sight.py SLUS_200.14 [--table]` | Reads AC2's lock-on marker tables (0x3C9710 groups, 0x3C9760 missile boxes, 0x3C9B20 digits); `--table` prints `battle_hud_gen2.c`'s `k_mk` tables. Notes: `docs/research/gen2-hud.md` |
| `catalogue.py F_FOLDER OUT.json` | Reads every JOIN package from one stitched stream (needed for Another Age, whose file IDs drift) |
| `fx_view.py FX_FOLDER ID... [--front]` | Draws AC2 effects (acr-import's `gen2/ac2/fx`) over their life, with an AC-tall bar for scale. Notes: `docs/research/gen2-effects.md` |
| `cls.py`, `fp.py`, `scan.py`, `hd.py` | First-pass fingerprinting and a hex dump |

## split_bin.py
Splits AC2DATA.BIN / AC25DATA.BIN (or the .iso) into per-ID files with the 32 KB offset fixed. Detects the shift from JOIN/model headers, writes `split/<group>/NNNNN.bin` next to the rip, and checks every shop package name record. Run: `python split_bin.py [PATH]`.
- `compare_shop.py AC2_F AA_F`: new / changed shop parts between AC2 and Another Age.

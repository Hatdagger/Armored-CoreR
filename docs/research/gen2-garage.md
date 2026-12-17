# Gen 2: Armored Core 2's garage and shop (Phase B step B2, 2026-12-14)

Where the Gen 2 garage's rules come from and what is still a guess. Code: `src/gen2/acr_gen2_garage.c` (rules,
shop, save file), `src/platform/sdl3/gen2_garage.c` (GARAGE > GEN 2 GARAGE), `tools/acr_import/acr_models_ac2.c`
(`export_shop`, `copy_sources`, `acr_ac2_assemble`).

## The parts list
- acr-import writes `gen2/ac2/shop.toml`: all 202 AC2 shop parts (F 3400-3765; the back units' second set
  3660-3691 is the first set's left-side copy and isn't listed). Per part: F id, category, name, type, price,
  maker, the record's 32 u16 words from +114 (gen2-archive.md, "Parts record stat fields") and, for weapons, the
  file 10 row's attack, ammo, ammo price / energy a shot and reload. Counts per category match the Prima guide.
- `gen2/ac2/src/` gets the disc files an AC is built from (file 10, the B block 300-899, the F block): about
  110 MB. The garage's AC is built from them by the same code that builds GEN 2 TEST's ACs and the arena Ravens
  (`export_ac`), so a garage AC looks, animates and is read (build.toml) exactly as those do. ~50 ms an AC.

## The rules (from the disc)
AC2's own text is on the disc: the help pages (AC2DATA.BIN file 1997, "01 Game Flow \ 02 AC Assembly") and the
garage's messages (file 3303, message sets 0-7).

| Rule | AC2's words | How it is applied |
|---|---|---|
| Required parts | "Minimum Parts Requirement: External: Core/Head Part/Arm Part/Leg Part/Booster. Internal: Generator/FCS/Radiator"; message 6.0 "Your equipment is incomplete." | booster not needed on legs with their own (below) |
| Legs | "Each leg part has its own maximum weight capacity (LEG WP). If this weight is exceeded, you cannot begin a mission." 6.1 "Your AC is overweight." | every part but the legs against legs w12 (the compile's `upper_weight`) |
| Core | "Each core part has its own maximum weight capacity (CORE WP). If this weight is exceeded by the combined weight of the equipped arm or weapon parts, you cannot begin a mission." 6.2 "Arms are overweight." | arms + right + left arm weapon against core w11 (see below) |
| Energy | "If the total energy consumption of all equipped parts exceeds the generator's energy output value, you cannot begin a mission." 6.3 "Energy output insufficient." | every part's w1 against generator w7 |
| Optional parts | "the total number of slots occupied by the optional parts cannot exceed the core's maximum number of available slots"; 0.0 "Not enough open slots." | option w7 against core w13 low byte |
| Booster | 2.1 "Unequipped the booster." | caterpillar and hover legs (w11 low byte 3, 4) take it off and refuse one |
| Weapon arms | 2.2 "The right and left-hand weapons have been removed." | arms w11 low byte non-zero (0x101, 0x102 on F 3444-3452; 0x300 on arm units) |
| Two-slot back units | 2.5 "Shoulder parts have been removed." | back w7 low byte 1 (EWX/ZWX units, ZXR-S/STEALTH); kept in the right slot, as the Ravens' records keep them |
| Shop | "The selling price is the same as the purchase price." "If your balance is negative, you are not allowed to sell the parts that make up the minimum requirement" | buy needs the credits; only spare (unfitted) parts sell |

The order of the sortie check is message set 6's order.

**Evidence from the arena Ravens** (the 64 assembled ACs, `gen2/ac2/arena`): every Raven with an EWX/ZWX unit has
its left back slot empty, every weapon-arms Raven has no arm weapons, and every Raven's arms + arm weapons are under
its core's w11 (back units added, many are over: so back units don't count against the core). The legs and energy
rules are broken by many top Ravens (e.g. rank 1 carries 7718 on 5312 legs), so the computer's ACs are not held to
them; the player's are.

## A new game (AC2's starting money and parts)
Read from the game's code (SLUS_200.14, the USA disc's program), 2026-12-17:
- **Money: 5,000 C.** 0x102378 clears the player's data (0x3B8C80, 0x290 words), then stores 0x1388 into its first
  word, the credits (the arena's pay at 0x253C14 adds to the same word, capped at 9,999,999; 0x105CE8 floors it at
  -9,999,999). 0x102450 does the same after the game is over: 0x100B40 calls it when the credits are below
  **-50,000** (not modelled in ACR).
- **Parts owned: the starting AC's twelve.** 0x1ECC68 (new game, when the byte at gp-0x48A0 is 0) fills three
  per-part tables of 15 categories x 64 bytes at 0x409F10 + player x 0xA480 + 0x8000: +0x16E0 parts owned
  (0x4135F0), +0x1AE0 (0x4139F0, cleared), +0x1EE0 parts on sale (0x413DF0). Every part is first put on sale (1;
  2 for back units 0-24), then 79 are taken off: the twelve it gives the player and 67 that come later (mail,
  missions: the KARASAWA-MK2, LS-MOONLIGHT, ZXR-S/STEALTH ...). 0x1EDC90(table, category, index) is how a part
  is given later: 0 puts it on sale (mail, 0x259E14), 1 into the garage (an arena prize, 0x253C74); a part
  already in any table is left as it is, so AC2 never has two of one part. Owned at the start (category: index):
  head 0 ZHD-GE/OHR, core 1 ECM-XR00, arms 1 EAN-S0, legs 0 ZLN-XX0/TP, booster 0 EBT-GE, FCS 0 DOX-105,
  generator 0 GPS-VA, radiator 0 RPS-MER/SA, back units 0 EWM-S602 and 20 ZRS-554/BW (both sides' copies),
  right arm 0 ZWG-RF/37, left arm 0 ELS-2772. No inside part, extension or optional part.
- **The AC:** 0x1EC570 writes the starting AC as one s32 index per category (head, core, arms, legs, booster,
  FCS, generator, radiator, inside, extension, back right, back left, right arm, left arm, then the optional
  parts' mask) for three ACs at 0x411F10 (0x3C bytes each): 0, 1, 1, 0, 0, 0, 0, 0, -1, -1, 0, 20, 0, 0, 0. So
  EWM-S602 missiles on the right back, ZRS-554/BW radar on the left. It passes AC2's check: load 3880 / 4954,
  arms 1583 / 3322, energy 4781 / 5782, 8065 AP.
- **In ACR** (`acr_gen2_garage_new`, `acr_gen2_garage_ac_start`): a new Gen 2 garage gets that AC, those parts and
  5,000 C, with the EVERY PART test switch off. Older saves keep what they have. Not modelled: parts off sale until
  mail or missions bring them (ACR has no AC2 missions yet, so the whole shop is open), one-of-each, the game over
  at -50,000 C.

## EXTENSION TP (looked into 2026-12-17: not a fitting rule)
The arms' "EXTENSION TP: Extension availability" (help, file 1997; the parameter list, file 3201, shows it for
arms and both kinds of weapon arms) is not checked when an extension or arms are fitted:
- The garage's messages (file 3303, set 2) have no extension message: changing arms only takes off arm weapons.
- No code in the program reads the high byte of the arms record's w11 (record +0x89; 3 on every arm unit, 1 on
  every weapon arm): the only byte loads at +0x89 are on other records (0x145A74 the core; 0x1BA99C and 0x1CACF8
  are not part records), no halfword load at +0x88 is shifted down, and the garage's arms comparison (0x1D2300)
  reads only the low byte (the weapon-arm kind).
- Arena Ravens fit extensions on weapon arms (B 362 / 372 records), and the starting arms (EAN-S0) have no pod
  markers on their model yet carry 3 like every arm unit.
So every extension fits every arm, as ACR already does. What the number looks like on AC2's own screen was not
found; ACR's garage doesn't show it.

## The 3D preview
GEN 2 GARAGE shows the AC turning on the right of the pages (16:9 screens; a 4:3 screen keeps the pages in the
middle and no AC). It is the AC built, or with the part in view tried on: the ASSEMBLY list's highlighted part, or
the SHOP's (a back unit on the right shoulder). It is built by the same `acr_ac2_assemble` as the sortie AC, about
25 ms on a PC, on a thread of its own 0.18 s after the part in view stops changing, into gen2/garage-preview-0 and
-1 in turn (one shown while the other is built). `gen2_ac.c` now keeps each part texture by its PNG's bytes, so
building again doesn't add textures the renderer can't free.

## Not settled
- **Arms load:** the help text says "arm or weapon parts"; back units are left out on the Ravens' evidence. A
  PCSX2 check: a build over the core's limit only with back units.
- **Clearing the game** lets an overweight AC sortie (a fan FAQ: "It will still say overweight, but you'll be able
  to battle with it"; the arms too). Not modelled.
- **Inside parts, extensions and optional parts** count for weight, drain and slots; in a fight only SP-BCNDR,
  SP-CIR-K and SP-CBRK do anything yet (acr_gen2_compile.h), and inside weapons don't fire. Extensions work since
  2026-12-17 (gen2-extensions.md).
- Option slots: core w13 low byte (8-21 on AC2's cores) has not been checked against a shop screen.

# Gen 2: Armored Core 2's garage and shop (Phase B step B2, 2026-12-14)

Where the Gen 2 garage's rules come from and what is still a guess. Code: `src/gen2/acr_gen2_garage.c` (rules,
shop, save file), `src/platform/sdl3/gen2_garage.c` (GARAGE > GEN 2 GARAGE), `tools/acr_import/acr_models_ac2.c`
(`export_shop`, `copy_sources`, `acr_ac2_assemble`).

## The parts list
- acr-import writes `gen2/ac2/shop.toml`: all 202 AC2 shop parts (F 3400-3765; the back units' second set
  3660-3691 is the first set's right-side copy and isn't listed). Per part: F id, category, name, type, price,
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

## Not settled
- **Arms load:** the help text says "arm or weapon parts"; back units are left out on the Ravens' evidence. A
  PCSX2 check: a build over the core's limit only with back units.
- **Clearing the game** lets an overweight AC sortie (a fan FAQ: "It will still say overweight, but you'll be able
  to battle with it"; the arms too). Not modelled.
- **EXTENSION TP** (arms: "extension availability") is not decoded; every extension fits every arm. Arms w11 high
  byte (3 on arm units, 1 on weapon arms) is the likely place, but Ravens carry extensions of both kinds on weapon
  arms.
- **Starting money and parts:** a new Gen 2 garage gets the test AC and 0 credits, with the test switch (every part
  free) on, until AC2's own new-game values are found.
- **Inside parts, extensions and optional parts** count for weight, drain and slots; in a fight only SP-BCNDR,
  SP-CIR-K and SP-CBRK do anything yet (acr_gen2_compile.h), and inside weapons don't fire. Extensions work since
  2026-12-17 (gen2-extensions.md).
- Option slots: core w13 low byte (8-21 on AC2's cores) has not been checked against a shop screen.

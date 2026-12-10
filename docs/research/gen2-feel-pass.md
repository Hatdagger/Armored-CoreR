# Gen 2 feel pass (roadmap step 5)

The Gen 2 AI opponents compared with Armored Core 2's own code (SLUS_200.14) and disc, item by item from the
roadmap's Phase A readiness checklist. What matched, what was fixed, and what still needs a side-by-side
recording on PCSX2. Started 2026-12-10.

## Readiness checklist, feel items

| Item | State | Evidence |
|---|---|---|
| Boost, jump and ground speed | Matches the code | `acr_gen2_compile` / `acr_gen2_move` were checked against the game's own routines in a MIPS emulator (131 builds, 4000 random cases, no differences; gen2-movement.md). Walking comes from each AC's motion set (`gait.toml`). Still wanted: AC2's HUD on PCSX2 against the predictions in gen2-movement.md "Unconfirmed". |
| Energy drain and recharge | **Fixed** (below) | Booster, overboost and blade energy were already AC2's. Energy weapons paid from the wrong bar. |
| Heat build-up and overheating | **Fixed** (below) | Cooling, limit, overheat damage were AC2's; hits heated at the VS rate. |
| Weapon damage, reload and ammo | **Fixed** (below) | Attack, ammo, heat and impact are the disc's raw numbers (acr-import). Damage taken used the VS rate; reloads were rounded to whole Gen 1 steps. |
| Arena AIs fight like their originals | Open | AC2's AI code is not traced yet. `ai.toml` is still the first mapping of the Ravens' behaviour tables (gen2-arena.md). Overboost and shield use are ACR's own rules. Needs the code traced and PCSX2 recordings. |
| Gen 1 ACs still feel like Gen 1 on AC2 stages | No change | Nothing here touches a Gen 1 AC: every change is on a fighter with `gen2` set or an AC2 weapon. All Gen 1 tests pass, with and without `ACR_GEN2`. |

## Fixes (2026-12-10)

### Damage and heat rates: the arena's, not VS

AC2's damage routine (`0x13FD00`) and hit-heat routine (`0x13ECB0`) both read the byte at `0x2B6902`:

- set (two-player VS): damage x `vs_damagerate` 3.6 (`0x429334`), heat x `vs_heatrate` 2.6 (`0x42933C`);
- clear (arena, story): damage x 1.71 (`0x4293A8`), or x `p1_damagerate` 2.0 (`0x429330`) when the pilot record's
  +0x60 Hard flag is set (the human only); heat x `p1_heatrate` 1.0 (`0x429338`).

The Gen 2 opponents had the VS rates. They fight in the arena, so they now take **x 1.71 damage and x 1.0 heat**
(`ACR_GEN2_ARENA_DAMAGE_PCT`, `ACR_GEN2_ARENA_HEAT_PCT`, `acr_gen2_body_fit`). They lose AP about half as fast
as before (3.6 / 1.71 = 2.1) and overheat 2.6 times more slowly, as in AC2's arena. The VS rates stay defined
for Phase B's Gen 2 versus.

The Gen 1 side is unchanged: a Gen 1 AC takes Gen 1 damage, and AC2 heat on a Gen 1 AC keeps the cross-generation
gauge (gen2-cross-gen-design.md). Balance comes later.

Not done: AC2 turns incoming heat into temperature at most 90 a frame (`temperature_maxadd`); ACR adds a hit's
heat at once. Only a hit over 375 heat (90 / 0.24) is spread over more than one frame, and the total is the same.

### Energy weapons pay from the AC2 bar

AC2's shot check (`0x148090`) and payment (`0x13EC60`): an energy weapon (slot flag 0x20) fires only when the AC is
not charging (unit +0x10 flag 0x4) and its energy (unit +0x08) is **at least** the cost (slot +0x1C = weapon row +6),
then takes the cost off. In ACR the Gen 2 opponent's energy weapons paid from its unused Gen 1 bar, so KARASAWA-MK2,
the pulse and plasma rifles and the back energy cannons never drained the AC2 energy at all.

Now (`gen2_energy_on`, main.c and acr_gen1_battle.c `pay_shot`): each step the AC2 body's energy, full bar and
charging flag are copied into the fighter; its energy weapons check and pay by AC2's rule; what they spent comes
off the AC2 body after the step. ACR's AI also reads this bar (`acr_gen1_ai_look`), so it stops boosting and
firing energy weapons when the AC2 bar is low or charging, instead of seeing a full Gen 1 bar.

### Reload in AC2 frames

AC2 counts a weapon's reload (row byte 0x10) in frames, 60 a second (`0x149BF0`). acr-import turned it into whole
Gen 1 steps (2.727 frames each), so short reloads were off by up to half a step: ZWG-AR/K (3 frames) fired 22 times
a second instead of 20, the 5-frame machine guns 11 instead of 12, CNG4000 (6 frames) 11 instead of 10.

Now an AC2 weapon (`gen2_reload` from the part's `[gen2]` table) on an AC2 body sets its refire wait from the
reload in frames and carries the leftover part of a step to the next shot (`refire_wait`), so over time it fires
at AC2's rate. Imports already have `gen2_reload`: no re-import needed.

## Still to do in step 5

1. **The arena AI.** Trace AC2's AI code: what the four situation tables are for, how the behaviours
   (RETURN REGION, ROUND HOPPING, OBOO ATTACK ...) move and shoot, and its shield and overboost use. Then replace the
   first mapping in `ai.toml`. Needs PCSX2 recordings of the same Ravens to compare.
2. **HUD checks on PCSX2** for the movement predictions (gen2-movement.md "Unconfirmed").
3. **Stage collision classes** (gen2-stages.md): still lent from Gen 1.
4. The `pilot kind` byte (+0x71) that halves incoming heat when 3 or more (`0x13ECB0`, AC +0xBD8): not identified.

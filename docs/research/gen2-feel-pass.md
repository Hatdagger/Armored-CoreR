# Gen 2 feel pass (roadmap step 5, and Phase B step B6)

The Gen 2 AI opponents compared with Armored Core 2's own code (SLUS_200.14) and disc, item by item from the
roadmap's Phase A readiness checklist. What matched, what was fixed, and what still needs a side-by-side
recording on PCSX2. Started 2026-12-10.

## Readiness checklist, feel items

| Item | State | Evidence |
|---|---|---|
| Boost, jump and ground speed | Matches the code | `acr_gen2_compile` / `acr_gen2_move` were checked against the game's own routines in a MIPS emulator (131 builds, 4000 random cases, no differences; gen2-movement.md). Walking comes from each AC's motion set (`gait.toml`). Still wanted: AC2's HUD on PCSX2 against the predictions in gen2-movement.md "Unconfirmed". |
| Energy drain and recharge | **Fixed** (below) | Booster, overboost and blade energy were already AC2's. Energy weapons paid from the wrong bar. |
| Heat build-up and overheating | Matches the code | Cooling, limit, overheat damage and the arena's hit-heat rate (VS, x 2.6) are AC2's. |
| Weapon damage, reload and ammo | **Fixed** (below) | Attack, ammo, heat and impact are the disc's raw numbers (acr-import); damage taken is the arena's (VS) rate. Reloads were rounded to whole Gen 1 steps. |
| Arena AIs fight like their originals | Open | AC2's AI code is not traced yet. `ai.toml` is still the first mapping of the Ravens' behaviour tables (gen2-arena.md). Overboost and shield use are ACR's own rules. Needs the code traced and PCSX2 recordings. |
| Gen 1 ACs still feel like Gen 1 on AC2 stages | No change | Nothing here touches a Gen 1 AC: every change is on a fighter with `gen2` set or an AC2 weapon. All Gen 1 tests pass, with and without `ACR_GEN2`. |

## Fixes (2026-12-10)

### Damage and heat rates: the arena uses the VS ones (no change)

AC2's damage routine (`0x13FD00`) and hit-heat routine (`0x13ECB0`) both read the battle-mode byte at `0x2B6902`:

- non-zero: damage x `vs_damagerate` 3.6 (`0x429334`), heat x `vs_heatrate` 2.6 (`0x42933C`);
- zero: damage x 1.71 (`0x4293A8`), or x `p1_damagerate` 2.0 (`0x429330`) when the pilot record's +0x60 Hard flag
  is set (the human only); heat x `p1_heatrate` 1.0 (`0x429338`).

The byte is set at `0x100450` from the main menu's choice: 0 for the story missions, **2 for the arena** (the only
mode in which the AI opponent code is set up and run: `0x10076c` calls the AI init `0x133460`, `0x10895c` the AI
step `0x132680`, both only when the byte is 2), 1 and 3 for two-player VS. So AC2's arena fights take the VS rates,
x 3.6 damage and x 2.6 heat, which is what ACR's Gen 2 opponents already had. Part 1 of this pass first read the
arena as the story rates (an earlier note said so) and changed them; that was corrected before merging
(2026-12-14). The constants are now named for where they apply: `ACR_GEN2_ARENA_*` = `ACR_GEN2_VS_*`,
`ACR_GEN2_STORY_*` for later mission work.

Not done: AC2 turns incoming heat into temperature at most 90 a frame (`temperature_maxadd`); ACR adds a hit's
heat at once. Only a hit over 144 heat (90 / 0.24 / 2.6) is spread over more than one frame, and the total is the same.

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

## Phase B: the player's own AC2 AC (step B6, 2026-12-17)

You flying an AC2 AC (GEN 2 TEST with GEN 2 PILOT set, the AC2 arena in your Gen 2 garage AC, Gen 2 VERSUS) compared
with AC2's code (SLUS_200.14), control by control. The player's AC runs the same AC2 body as the Gen 2 opponents
(`acr_gen2_link`), so everything Phase A checked for them holds for you too; this pass looked at what only a
player touches: the buttons, the overboost button, weapon switching and the view tilt.

### Checklist

| Item | State | Evidence |
|---|---|---|
| Walk, ground boost, jump, air, landing | Matches the code | Same body as the opponents: `acr_gen2_move` was run against the game's own routines in a MIPS emulator (Phase A, gen2-movement.md). Your pad gives AC2's buttons (`acr_gen2_link_input`): D-pad or stick to move and turn, L1 / R1 strafe, boost held. AC2's pad is digital, so a half-pushed stick is a full press, as in AC2. |
| Turning | Matches the code | AC2's turn routine (`0x140af8`) on the AC2 body; the turn speed and acceleration come from the build (compile, emulator-checked). |
| Overboost timing | **Fixed** (below) | Was a 90-frame charge from the press, cancelled by a second press. AC2: the core opens first, a second press while charging does nothing, and the core must close before the next one. |
| Overboost speed, cost, flight | Matches the code | `st_overboost` (`0x13d650`) and the energy table, emulator-checked in Phase A. |
| Energy bar, boost and weapon costs | Matches the code | Your energy weapons pay from the AC2 bar (B1, same rule as Phase A's fix for opponents). |
| Weapon reload | Matches the code | AC2 frames, carried over between steps (Phase A). |
| Weapon switching | **Fixed** (below) | Was Gen 1's rule (the switch waits out the refire). AC2 switches at once and keeps each weapon's reload. |
| View tilt (LOOK UP / DOWN) | **Fixed** (below) | Was Gen 1's tilt (instant 41 units a tick, 66 degrees). Now AC2's: speeds up and slows down, 67.5 degrees. |
| Blade, shield | Matches the code | AC2's blade start, lunge and wait (`0x13fb38`, Phase A #353); the shield button by AC2's rule (#391). |
| FCS lock, missile lock | Matches the code | Your FCS part's boxes, lock times and sight speed from the disc (`gen2_pilot_fit`, #355 / #391). |
| Damage and heat taken | Matches the code | The arena and VS rates (x 3.6, x 2.6); AC2 uses the same for the human in the arena (mode byte 2). The story's Hard rate (x 2.0) waits for missions. |
| Camera distance and lag | Not checked | ACR's Gen 1 chase camera follows the AC2 body. AC2's camera code is not read. Needs a PCSX2 side-by-side. |
| A newly drawn weapon's arm or back-unit motion | Open | AC2 also waits for the arm or back unit's draw motion before the new weapon fires (`0x148290`); ACR has no such wait yet (the cannon fold aside). |
| Boost taps shorter than one Gen 1 step | Open | ACR reads held buttons once a Gen 1 step (22 a second) and runs 2-3 AC2 frames on them; AC2 reads them every frame. Overboost and blade presses are latched, the boost button is not. A tap under 45 ms could be missed. Not reported in testing. |
| Overboost needs build bit 20 | Open | AC2 starts an overboost only when bit 20 of the build word (unit +0x7a0) is set. Every AC2 core has an overboost, so this is likely "has a core", but it is not confirmed. |
| LOOK UP + LOOK DOWN + OVER BOOST | Open (found) | With build bit 21 set, holding both look buttons and pressing overboost runs a two-stage timer (unit +0x81e, then +0x820 frames): the energy bar is emptied and the AC is put into charging, with HUD flags 0x40 / 0x80. Which parts set bit 21 is not known. Not ported. |
| Weapon fire with the button held | Not checked | ACR fires guns while held (Gen 1's rule). AC2's per-weapon fire styles (`0x1487d4`, `0x1496b0`) are not compared yet. |

### Overboost (task at unit +0xd0)

The overboost is a small task with five phases (`0x141b20`, handlers at `0x3c7ff0`):

0. **Idle** (`0x141d60`): a press of OVER BOOST (unit +0x74a, the pressed mask) starts phase 1, charging or not.
1. **Core opens** (`0x141d68`): plays the overboost sound and blends motion 62 into the core's node group over 10
   frames (`0x1281a8` returns once the blend is complete); then phase 2. No checks here.
2. **Charge** (`0x141df8`): every frame, called off (phase 4) if the AC is charging, a battle flag (+0xea) is set or the
   energy is under the ignition cost; at frame 60 the back units' group blends to motion 62 too; at frame 90 the
   ignition cost is paid, the AC is put in state 16 (a kneeling AC stands first) and phase 3 starts.
3. **On** (`0x1421d8`): sets the overboost flag (+0x16 bit 0x20). The task's main routine puts it out (`0x13df30`) on a press,
   when the AC runs dry (charging) or when +0xea is set: on the ground (within 0.001) the AC goes into the slide
   (state 6), otherwise into the air (state 8), and phase 4 starts.
4. **Core closes** (`0x1421e8`): blends both groups back to motion 0 over 60 frames, then phase 0.

So from the press to ignition is 10 + 1 + 91 frames (102 counting the press), a second press while charging does
nothing, and after an overboost (or a called-off charge) the button does nothing for about a second. The port
(`overboost_switch`, `ACR_GEN2_OB_*`) now follows this. Before, it lit after 90 frames, a second press called the
charge off, and a hard landing called it off too (not in the code: removed). The 10 and 60 frames are blend lengths;
if the AC's motion data had no motion 62 the opening would take one frame. The motion sets run to motion 67 (63-65 are the overboost poses), so 62 is very likely there; not checked part by part.

### Weapon switching

AC2's switch (`0x147e40`) picks the next weapon with ammo (skipping slot type 5) and puts it in hand on the press.
Each weapon slot (unit +0x19e0 + slot x 0x200) has its own refire wait (+0x12), and the frame update (`0x14a47c`)
counts it down only for the weapon in hand. So you can switch in the middle of a reload, the new weapon fires as
soon as its own wait (and its draw motion) allows, and the weapon you put away still owes the rest of its reload
when you come back to it.

Gen 1 waits for the refire to end before the switch happens (VS `0x80083044`). For an AC2 body (`f->gen2`) the
battle now switches at once and keeps each weapon's wait in `gen2_wait[]` (acr_gen1_battle.c). This also applies
to the Gen 2 opponents. Gen 1 ACs are unchanged.

### View tilt

AC2's tilt (`0x13e9d0`, constants at `0x4299c8`: 27, 0.00136, 0.009, 0.027, -1.1781, 1.1781):

- LOOK UP or LOOK DOWN held: the tilt speed grows by 0.00136 rad a frame up to 0.027 (93 degrees a second, reached
  after 20 frames);
- neither: the speed drops by 0.009 a frame to 0 (3 frames);
- limits +-1.1781 rad (67.5 degrees), the speed zeroed there;
- both held: the tilt is set level and held there for 27 frames, unless one of them is pressed again.

ACR's Gen 1 tilt moves 41 units a tick at once, to 751 units (66 degrees). `acr_gen2_link_look` now runs AC2's rule
for your AC2 AC each AC2 frame and writes the Gen 1 AC's pitch. AC2 sets the tilt level at once and its camera eases
round; here the tilt itself eases back over the 27 frames, as ACR's camera follows the tilt directly.

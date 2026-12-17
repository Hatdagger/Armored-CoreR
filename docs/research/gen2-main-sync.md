# Gen 2 vs main: sync review (2026-12-17)

What main (non-Gen 2) merged between 2026-12-03 and 2026-12-17 (#343-#446), checked against the Gen 2 code
(`ACR_GEN2`). Do the next sync from where this one stopped: merges after #446, and #442 (title screen: its demo fight is
`g_rogue_fight` 6, so `GEN2_ON()` stays off) and #445 (garage QoL: Gen 1 garage only), also checked.

CI already builds and tests the Gen 2 game on every push (build.yml row `windows-x64-gen2`), so compile breaks
show at once. This review looks for what CI can't see: shared features that skip or misread AC2 ACs.

| Main change | Touches Gen 2? | Result |
|---|---|---|
| #360 keyboard and mouse (mouse aim) | yes: GEN 2 PILOT turning | **Fixed**: AC2 turn follows how far the mouse / right stick turns (`turn_amount`). F12 overboost, `[` `]` opponent keys still free. |
| #373 HEAT HAZE, boost flames | yes: AC2 ACs had no rig | **Fixed**: `gen2_ac_rig` -> `fx_set_rig`. |
| #384 vibration | reads `battle.f[k].ap`, which the Gen 2 link keeps | works as is |
| #395 missiles lead (rules 44) | AC2 back missiles borrow a Gen 1 part's flight (`behave_as`), `lead` included | works as is (needs a MoA import from 2026-12-11 or later, as Gen 1) |
| #397-#399, #403, #409, #427, #431 big matches, co-op, 4-way split | Gen 2 stays 1v1 / offline (`GEN2_ON()` off in split / online) | no drift |
| #404 no opponent name at the top | Gen 2 test pilot line removed with it | owner's choice, kept |
| #405 team intro | only for matches bigger than 1v1 | no drift |
| #429, #432 ACR ARENA (arenas 11, 12) | AC2 ARENA keeps number 10 | no clash |
| #370, #375 stages 101-160, 170-176 | AC2 stages are 1000 + id | no clash |
| #440 stage vertex buffers | AC2 stages load and free through the same `demo_stage` calls | no drift |
| #362 blade waves | Human PLUS only (not in AC2) | n/a |
| missions, factions, mission builder, rankings, training (#356-#446 rest) | no Gen 2 code | n/a |

Still open (not drift): AC2 flame / beam colours (default orange / blue), the Gen 2 build has no Linux CI row
(built here on Linux with `-DACR_GEN2=ON`: clean, all 61 tests pass).

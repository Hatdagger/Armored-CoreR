## 2026-12-17: [Gen2] AC2's own warning beeps

**Why.** Owner's Gen 2 task list, 2026-12-17: AC2 warning beeps for Gen 2 ACs (follow-up to the AC2 sounds).

**Now.** In `ACR_GEN2` builds an AC2 AC you fly beeps as AC2 does: code 22 every half second while its energy is out
and charging, code 23 every half second under a tenth of its AP, code 27 every second while it runs hot (over 0.8 of
its temperature limit). Gen 1's low-AP, red-zone and drained beeps no longer play for it. Traced in SLUS_200.14:
docs/research/gen2-sound.md "Warning beeps". Gen 1 ACs and older imports without the AC2 bank are unchanged.

**Way back.** Remove `g2_warn_beeps` and its call in src/platform/sdl3/sfx.c.

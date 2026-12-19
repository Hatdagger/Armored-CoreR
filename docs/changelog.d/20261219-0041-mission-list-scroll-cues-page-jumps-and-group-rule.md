## 2026-12-19: Mission list scroll cues, page jumps and group rules

**Why.** A mission folder with 60+ jobs showed 14 rows with only a small "1-14 / 66" count, so nothing told you the list went on.

**Now.** When a list is longer than the screen: a yellow scroll bar on the right of the list, "^ N MORE ABOVE" above the first row, "v N MORE BELOW  L1/R1: PAGE" under the last, and L1/R1 jump a page. Our own missions get a thin rule where a new ten starts (C9 | C10, C19 | C20), so the list reads in groups. All inside 640 x 480. Code: `draw_list`, `id_group` and the MS_LIST input in `src/platform/sdl3/missions.c`.

**Way back.** Revert the PR (one file of code, no save or data change).

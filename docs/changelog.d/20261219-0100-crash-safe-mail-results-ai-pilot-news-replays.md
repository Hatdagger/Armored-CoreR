## 2026-12-19: Crash-safe mail, results, AI pilot, Raven News and replay files

**Why.** The 2026-12-17 audit made saves, settings and arena progress crash-safe (`acr_save_file`: write `<file>.new`, then rename), but mail, the results queue, AI pilot files, Raven News and saved replays were still written in place, so a crash or dead battery mid-write could leave them cut short or empty.

**Now.** They all go through `acr_save_file`. Files written piece by piece build in memory first (new `acr_save_begin` / `acr_save_end` in `src/platform/sdl3/pref_path.c`). No file format change.

**Way back.** Revert the PR. Files on disk are the same format either way; a leftover `<file>.new` is harmless.

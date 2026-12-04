# Where saves are kept

Saves, settings, Arena and Rogue Arena progress, mail, controls, emblems and the AI pilot all live in one folder
(`acr_pref_path()`, `src/platform/sdl3/pref_path.c`).

| Platform | Folder | Disc import |
|---|---|---|
| Windows (portable, the default since 2026-12-04) | `saves\` next to `armored-corer.exe` | `import\` next to the game |
| Windows (no `portable.txt`) | `%APPDATA%\Hatdagger\Armored-CoreR\` | `import\` next to the game |
| Linux / Steam Deck | `~/.local/share/Hatdagger/Armored-CoreR/` | `import/` next to the game |
| Android | the app's private storage (`/data/data/io.github.hatdagger.armoredcorer/files/`) | inside the same folder |

`ACR_PREF_DIR` overrides all of these (the ACR Ranker's fight copies, tests).

## Portable Windows (2026-12-04)
- The Windows zip ships `portable.txt` (from `tools/windows/portable.txt`). While it sits next to the game, the
  folder is `saves\` beside it, so the whole game folder can be copied to another PC or a USB stick.
- **Old installs move over by themselves:** the next in-game update unpacks `portable.txt` too. On the first start
  with it, everything in `%APPDATA%\Hatdagger\Armored-CoreR` (except the updater's `update` staging folder) is
  copied into `saves\`. The old folder is never changed or deleted, so it stays as a backup.
- The copy only happens when `saves\` doesn't exist yet; after that the two folders are separate.
- If `saves\` can't be made (a read-only install, e.g. under Program Files), the game uses `%APPDATA%` as before.
- To go back: delete `portable.txt`. The game then reads `%APPDATA%` again (not what was saved in `saves\`).

Android has no portable mode: Android keeps app files private. Uninstalling the app deletes its saves and import.

**Way back:** revert the PR. `pref_path.h` returns to the inline `SDL_GetPrefPath` / `ACR_PREF_DIR` version, and the
build stops shipping `portable.txt`. Players who already moved keep playing from `%APPDATA%` (their old saves, from
before the move).

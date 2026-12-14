# Where saves are kept

Saves, settings, Arena and Rogue Arena progress, mail, controls, emblems and the AI pilot live in one folder
(`acr_pref_path()`, `src/platform/sdl3/pref_path.c`), unless Android's SAVE LOCATION moved the progress (below).

| Platform | Folder | Disc import |
|---|---|---|
| Windows (portable, the default since 2026-12-04) | `saves\` next to `armored-corer.exe` | `import\` next to the game |
| Windows (no `portable.txt`) | `%APPDATA%\Hatdagger\Armored-CoreR\` | `import\` next to the game |
| Linux / Steam Deck | `~/.local/share/Hatdagger/Armored-CoreR/` | `import/` next to the game |
| Android | the app's private storage (`/data/data/io.github.hatdagger.armoredcorer/files/`) | inside the same folder |

The owner's AC1 workbench (`docs/AC1-WORKBENCH.md`) keeps its Ravens in `ac1-workbench/` in the same folder.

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

## Android: SAVE LOCATION (2026-12-04)
**Where:** hub DATA column (and SYSTEM page) > **SAVE LOCATION**. For one save on several devices, synced by an app
such as Syncthing.

- **What moves** (`acr_save_path()`): `saves/`, `current-save*.txt`, `arena.toml`, `community.toml`, `rogue-*`,
  `emblems/`, `ai-pilot/`, `gen2-garage.toml` (Gen 2 builds' GEN 2 GARAGE; its built AC, `gen2/garage-ac/`, stays
  and is built again). **What stays on each device** (`acr_pref_path()`): settings, controls, mail, the updater,
  the disc import (about 1 GB) and the Community Arena caches. Each device still imports its own disc.
- **CHOOSE A FOLDER:** first asks for Android's **All files access** (Android 11+; the storage permission on 6-10),
  because the saves stay plain files the game opens by path and Syncthing can see. Then Android's folder picker
  (`SaveFolder.java`); the folder must be on the device or its SD card (not Drive). The game checks it can write there.
  - Empty folder: this device's progress is copied in.
  - Folder already has saves (another device's): **USE THE SAVES IN THAT FOLDER** or **REPLACE THEM WITH THIS
    DEVICE'S**.
  - Then the game closes; the folder is used from the next start (named in `save-location.txt` in the app's folder).
- **USE APP STORAGE:** copies the folder's progress back into the app and uses the app's folder again.
- Nothing is deleted anywhere: the place left behind keeps its copy.
- Folder not reachable at start (SD card out, access taken away): the app's own folder is used and the page says so.
- **Play on one device at a time** and let Syncthing finish before switching; two devices writing the same save at
  once make Syncthing conflict copies.

Uninstalling the app deletes what is in the app's own folder (not a picked folder).

**Way back (portable Windows):** revert its PR. `pref_path.h` returns to the inline `SDL_GetPrefPath` / `ACR_PREF_DIR` version, and the
build stops shipping `portable.txt`. Players who already moved keep playing from `%APPDATA%` (their old saves, from
before the move).

**Way back (SAVE LOCATION):** revert its PR. Players who picked a folder go back to the app's own copy (from before
the move); their folder keeps the newer saves, and copying its files into the app's folder by hand restores them.

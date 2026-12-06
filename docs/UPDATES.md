# Updates (SYSTEM > SETTINGS > UPDATES)

Every platform updates itself from main via a GitHub release; no sign-in needed.

| Platform | Release | Done by |
|---|---|---|
| Android | `android-latest` | `Updater.java` (see ANDROID.md) |
| Windows / Linux | `desktop-latest` | `src/platform/sdl3/update.c` |

## Desktop (Windows / Linux)

- CI builds with `-DACR_BUILD_NUMBER=<run number>`; a local build is 0, so it always sees the release as newer.
- On each push to main, the `desktop-release` job uploads
  `armored-corer-windows-x64.zip`, `armored-corer-linux-x64.tar.gz` and
  `version.txt` (build, commit, date, Windows size, Linux size; uploaded last).
- The page uses the system's `curl` (download) and `tar` (unpack). Both come with Windows 10 1803+ and normal Linux distros.
  If curl fails it tries others: System32's `curl.exe`, then PowerShell (Windows); `wget`, then `python3` (Linux).
- How they are started (`update.c`, `spawn`): on Windows with `CreateProcessW` and `CREATE_NO_WINDOW`, never
  `SDL_CreateProcess`, whose default passes on the game's standard handles; a windowed game has none, so nothing
  started. On Linux through SDL without `LD_PRELOAD` / `LD_LIBRARY_PATH` (Steam's libraries break system tools).
- **Self-test:** `armored-corer --update-selftest report.txt` does the check, download and unpack with no window
  and writes what happened to the file (exit code 0 = all worked; nothing is installed). The build runs it on
  Windows and Linux; a player can run it to show why an update fails.
- Files are staged in `<pref>/update/new`. **RESTART AND UPDATE** writes
  `apply.bat` / `apply.sh`, starts it and quits the game. The script waits for the
  game to exit, copies the staged files over the install folder and starts the game again.
- Saves and settings live in the pref folder and are never touched. On PC the disc import is the `import`
  folder next to the program; the swap script only copies the new files over the install, so it stays. Updating
  by hand: unpack the archive over the existing folder (deleting the folder loses the import, not the saves).
- The install folder must be writable. Don't put the game in Program Files.
- **Steam Deck**: uses the Linux build. SteamOS ships `curl` and `tar`. Keep the
  game somewhere in your home folder (e.g. `~/Games/armored-corer`), not on a
  read-only path. If it was added to Steam as a non-Steam game, the restart
  relaunches it outside Steam; quit and start it from Steam again if you want
  Steam Input / the overlay back.

## Updates that need more from the disc (rule, 2026-11-30)

Owner's rule: if an update needs data from the disc, the player is told and it is done
**automatically on the next start**, never by asking them to re-import.

- The import keeps the disc's files (`<import>/unpacked`, `<import>/pp/unpacked`), so the disc
  itself isn't needed again.
- Add a probe + export to `acr_import_refresh_notify()` (`tools/acr_import/acr_import.c`): check
  for a file only the new export writes, and call `begin()` just before exporting. Give it a new bit.
- On start, `begin()` shows "THIS UPDATE NEEDS MORE FROM YOUR DISC. READING IT NOW..." (`refresh_notice`
  in `main.c`); afterwards `mail_disc_update()` adds a "DISC DATA UPDATED" notice listing what was added
  to MAIL's SYSTEM UPDATES thread (no NEW MAIL pop-up since 2026-12-03: the hub's MAIL entry glows while unread). Add the new bit's wording to `k_what` in `mail.c`.
- Nothing to add: no notice, no mail.

## Menu entry

UPDATES is listed under SYSTEM > SETTINGS and in the hub's settings column on
every platform (`garage.c`, `k_page_settings` / `k_col_items`). Until build
fix/pc-update-menu it was still inside `#ifdef SDL_PLATFORM_ANDROID`, so PC
builds had the updater code but no way to open it.

## Reverting

To remove the desktop updater, revert its PR. With it reverted, `update_supported()` returns 0 on PC
and the menu entry does nothing, as before. You can delete the `desktop-latest` release and tag by hand.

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
- Files are staged in `<pref>/update/new`. **RESTART AND UPDATE** writes
  `apply.bat` / `apply.sh`, starts it and quits the game. The script waits for the
  game to exit, copies the staged files over the install folder and starts the game again.
- Saves, settings and the disc import live in the pref folder and are never touched.
- The install folder must be writable. Don't put the game in Program Files.
- **Steam Deck**: uses the Linux build. SteamOS ships `curl` and `tar`. Keep the
  game somewhere in your home folder (e.g. `~/Games/armored-corer`), not on a
  read-only path. If it was added to Steam as a non-Steam game, the restart
  relaunches it outside Steam; quit and start it from Steam again if you want
  Steam Input / the overlay back.

## Menu entry

UPDATES is listed under SYSTEM > SETTINGS and in the hub's settings column on
every platform (`garage.c`, `k_page_settings` / `k_col_items`). Until build
fix/pc-update-menu it was still inside `#ifdef SDL_PLATFORM_ANDROID`, so PC
builds had the updater code but no way to open it.

## Reverting

To remove the desktop updater, revert its PR. With it reverted, `update_supported()` returns 0 on PC
and the menu entry does nothing, as before. You can delete the `desktop-latest` release and tag by hand.

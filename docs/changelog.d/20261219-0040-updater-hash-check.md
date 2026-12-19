## 2026-12-19: Updater checks downloads with SHA-256

**Why.** The auto-updater installed whatever it downloaded; a damaged or swapped file would be unpacked or installed.

**Now.** `version.txt` on the update releases now lists SHA-256 hashes: desktop lines 6 (Windows zip) and 7 (Linux
tar.gz), Android line 4 (APK). The PC updater (src/platform/sdl3/update.c) hashes the archive before unpacking and
the Android updater (Updater.java) hashes the APK while it streams, before the installer sees it; a mismatch shows
"Download damaged (hash check failed)" and nothing is installed. "Promote to stable" refuses to copy files that don't
match their hashes. Releases published before this (no hash lines, e.g. stable build 2442) are still taken unchecked
until the next build/promotion carries hashes.

**Way back.** `git revert -m 1 <merge commit>`. Old version.txt readers ignore the extra lines, so no release needs fixing.

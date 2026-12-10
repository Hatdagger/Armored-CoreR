# My missions: player-made mission files

Started 2026-12-10, as stage 1 of the mission builder. Owner: "Let's make a mission builder tool that anyone can use
and share. It would allow any map on disc and enemy on disc to be place anywhere. Player spawns set and keys / door
triggers or wave triggers etc". The owner picked a separate Windows builder app that sits next to the game's exe
and reads the player's disc import. The missions it makes have to play on every platform the game runs on.

Stage 1 is the game side. The game reads mission files the player keeps in a folder and lists them in their own
folder on the MISSIONS screen. The builder app saves to that folder. A file can also be written by hand, or copied
from another player.

## Where the files go

A folder named `missions` in the game's own folder (the folder with `settings.toml` and `mail.txt`):

| System | Folder |
|---|---|
| Windows | `%APPDATA%\Hatdagger\Armored-CoreR\missions` (or `saves\missions` next to the game on a portable install) |
| Linux / Steam Deck | `~/.local/share/Hatdagger/Armored-CoreR/missions` |
| Android | the app's own files folder, `missions` |

The game creates the folder when it starts. MAIN MENU > MISSIONS shows the whole path when the cursor is on
**MY MISSIONS**. Every `.toml` file in the folder is read each time the game starts, in name order, up to 96 files.

## The file

It is the same format as our own missions (`docs/missions/CUSTOM.md`, every key works), with two differences:

- `id` can be left out. The game gives each file its own id, `U-` plus 8 letters and digits made from the file
  name, so a player's file never clashes with ours or with another player's. The record of completed and failed
  missions is kept under that id, so renaming a file makes it a new mission there.
- The file stays out of the program. Nothing is built in, so a player needs no build tools.

A smallest file:

```toml
name      = "Test Raid"
requester = "Player"
map       = 4
layout    = "MOA-04"
win       = "destroy all"
time      = "5:00"
reward    = 20000
unit = ["16:2", 100, 0, 2000, 0]   # a Light MT of Master of Arena map 16
pages = [
  "A player-made test mission.",
]
```

A file with no disc data in it is what gets shared. It names maps and units by number. The player who plays it
needs the disc those maps and units come from in their own import. Without the disc the mission is greyed and the
briefing says which disc it needs. A unit from a disc that isn't imported is left out, and the log says so.

A file that can't be flown is left out of the list. The reason goes in the log, for example
`missions: broken.toml left out: map must be a mission map ...`.

## Code

- `src/gen1/acr_gen1_custom.{h,c}`: `acr_gen1_custom_user_add` / `_clear` / `_count` / `_id`; `acr_gen1_custom_find`
  also finds `U-` ids; `acr_gen1_custom_add_all` adds them after ours with `info.user` set.
- `src/platform/sdl3/missions.c`: `load_user_missions` (reads the folder at `missions_init`), the MY MISSIONS
  folder (`MF_USER`), the folder path on the folder screen.
- `src/gen1/acr_gen1_missions.h`: `ACR_GEN1_MISSIONS_MAX` 64 -> 224 and `ACR_GEN1_MISSION_RECORD_MAX` 48 -> 224.
  The old 64 was already too small (P4 + 34 of ours + MoA's 20 + PP's 17 = 72), so Project Phantasma's last
  missions were being cut off the list.
- Test: `tests/test_gen1_missions.c` `test_user_missions`.

## Next stages

2. The builder app (Windows): built 2026-12-10, see [BUILDER.md](BUILDER.md).
3. Map blocks and drawn perimeters: see [BUILDER.md](BUILDER.md).
4. Sharing by code through the relay: built 2026-12-10, see [SHARING.md](SHARING.md).
5. Triggers and scripting (waves, areas, keys and doors, unit paths, opening camera, voice lines).

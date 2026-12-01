# Saved builds (GARAGE > ASSEMBLY > BUILDS)

Owner's design, 2026-12-01. Several ACs kept in one garage, swapped in from ASSEMBLY.

## In the game

On **GARAGE > ASSEMBLY**, press **X** (Xbox layout; Square on a PlayStation pad, **F** on the keyboard).
A BUILDS window opens inside the ASSEMBLY screen:

- **+ SAVE CURRENT AC**: the AC as it stands (parts, options, paint, emblem, AC name, pilot name) becomes a new
  build. Inside a folder it goes in that folder.
- **+ NEW FOLDER**: names a folder (main list only; folders don't nest). Up to 8 folders.
- A **folder** row (`[ NAME ]`, with its build count): OPEN, RENAME FOLDER, DELETE FOLDER (the builds in it move
  to the main list; nothing is lost).
- A **build** row: LOAD, SAVE CURRENT AC OVER IT, RENAME AC, RENAME PILOT, MOVE UP / DOWN, PUT IN FOLDER, DELETE
  (asks NO / YES; the parts stay in the garage).
- **Y**: SORT this list (by name A-Z, newest first, oldest first). Only the folder you're looking at is sorted.
- **B**: back out of a folder, or close. **X** closes from anywhere in the list.

The right side shows the build under the cursor: names and its main parts. `>` marks the build the AC in the garage
came from. Up to 40 builds.

Names use an on-screen keyboard (A-Z, 0-9, `- . / '`, SPACE): **A** types, **B** deletes a letter (on an empty name
it backs out), **Y** or DONE finishes, **X** cancels. Renaming the build the AC came from renames the AC in the
garage too.

## Parts are shared

Builds only remember part numbers. Every part stays in the one garage, so every build can use every part you own,
and two builds can use the same part. Ownership stays as in the original (1 of each, 2 of a back weapon, 1 of a
two-slot back weapon).

**Selling a part a build uses is allowed** (owner's pick). The build keeps the part number. When it's loaded:

- a slot whose part is gone **keeps what is fitted there now** (an optional slot whose old part is also gone is
  left empty);
- an option that is gone stays off;
- the game's own fitting fix-ups then run over the whole AC (as for any loaded AC);
- the message line says how many parts were missing. In the list, a `!` marks such a build and its missing parts
  show in amber.

Buying the part back makes the build whole again; nothing else needs doing.

## Save file

Builds are stored in the save after the garage and `[missions]`, before the arena part:

```
[builds]   # saved builds (GARAGE > ASSEMBLY, X / Square): they share the garage's parts
next_saved = 5
active     = 3735928559
folder1    = "TANKS"
folder2    = ""
...

[build]
id         = 3735928559
saved      = 4
folder     = 1
ac_name    = "BRAVO"
pilot_name = "ONE"
emblem     = ""
parts      = [0, -1, 0, 1, 0, 1, 0, 40, 0, 0, 27]   # core, booster, head, arms, blade, hand, back_l, back_r, generator, fcs, legs
options    = [0]
paint      = [48 numbers, as the garage's]
```

The save `format` number is unchanged (3): the garage reader skips sections it doesn't know, so an older build of
the game still opens a save with builds (it drops them if it saves again). Player 2's save (split screen) has its
own builds. A Rogue Arena run has none (its garage is its own).

`id` is a random number made when the build is first saved and never changes. It's there for the community arena
below, so a build re-sent after changes can be matched to its older copy.

Code: `acr_gen1_builds_*` / `acr_gen1_build_*` in `src/gen1/acr_gen1_garage.c` (tests in
`tests/test_gen1_garage.c`), the window in `src/platform/sdl3/garage_builds.inc`, saving in `main.c`
(`hangar_save`, `hangar_open`, `hangar_load`, `p2_swap`).

## Sharing builds: UPLOAD and IMPORT (built 2026-12-01)

- **UPLOAD (SHARE CODE)** in a build's menu sends it to the relay and shows a code like `K7QX-M2PD` (X copies it).
  Uploading the same build again later replaces the older upload and keeps the same code.
- **+ IMPORT A BUILD (CODE)** in the list: type the code on the keyboard (dash optional). The build is added to the
  list (in the folder you're in) with a new id of its own; parts you don't own show in amber, as usual.
- What travels (`acr_gen1_build_share_write`):

```
ACRBUILD 1
player     = "ea1955a50f35c9dc"   # this save's player id, made on its first upload, kept in [builds]
[build]
id         = 3735928559           # the build's own id (no saved / folder: those are this save's)
ac_name    = "BRAVO"
...                               # pilot_name, emblem, parts, options, paint as in the save
```

  The emblem travels by name only; an emblem picture of your own doesn't come along.
- Relay: `relay/worker.js` keeps only a hash of the player id. Same player + same build id = the newer upload
  replaces the older one. Owner list for the Community Arena: `GET /v1/builds?latest=100` with the `ADMIN_KEY`
  secret (`relay/README.md`): newest first, one entry per player + build.
- Code: `garage_builds.inc` (`share_*`), `acr_gen1_build_share_*` / `acr_gen1_builds_insert` (tests:
  `test_build_share`), `net_relay.h`. Revert: docs/CHANGELOG.md, 2026-12-01 (build sharing).

## Later: a Community Arena (not built yet)

Owner's plan, 2026-12-01: the BUILDS window offers **UPLOAD** (and IMPORT by code) through the owner's Cloudflare relay
(matchmaking and build sharing, handled in its own chat).
The owner collects the uploads and makes a **Community Arena** from them.

- A sub-arena style list (like the MoA Sub-Arena: unranked, any opponent in any order).
- Refreshed with every game update (the list ships inside the update, nothing is fetched while playing).
- Holds the **100** latest submissions; when a new one comes in, the **oldest** is removed.
- **Duplicates:** a newer upload from the same player of the same build replaces their older copy.

What this needs, and what's already in place:

| Need | Status |
|---|---|
| A build as plain text that can travel | done: the `[build]` section above |
| Telling builds apart | done: the build's `id` |
| Telling players apart (for the duplicate rule) | done: `player` in `[builds]`, made on the save's first upload, sent with each upload. Duplicate = same player id + same build id (the relay replaces the older copy) |
| A way to send it | done: UPLOAD / IMPORT above. The owner's list (`GET /v1/builds?latest=100`, admin key) is already the newest 100 with duplicates replaced: the Community Arena list at update time |
| A pilot for each entry | to do: the original AI (the arena's normal brain) flying the uploaded parts; the pilot name from the build |
| Checks | to do: parts must exist on the disc and the build must pass the VS START check; names cleaned like the save's |
| Netplay | nothing new: entries are part numbers and names only, no disc data (rule of 2026-11-30) |

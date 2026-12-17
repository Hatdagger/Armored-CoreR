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
- **Start** (**T** on the keyboard) on a build row: LOAD at once, no menu (quick swap, 2026-12-17). The window
  opens on the build the AC came from (inside its folder), so swapping back is X, Start.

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

  The emblem travels by name only; an emblem picture of your own doesn't come along. (Online matches send the
  picture itself since 2026-12-15, docs/NETPLAY.md; build codes and the relay still don't.)
- Relay: `relay/worker.js` keeps only a hash of the player id. Same player + same build id = the newer upload
  replaces the older one (same code). Since 2026-12-03 (AI pilot training step 4) a shared build is code only:
  it never goes in the Community Arena. Owner list for the Community Arena: `GET /v1/builds?latest=100` with the
  `ADMIN_KEY` secret (`relay/README.md`): the same list as `/v1/community`.
- Code: `garage_builds.inc` (`share_*`), `acr_gen1_build_share_*` / `acr_gen1_builds_insert` (tests:
  `test_build_share`), `net_relay.h`. Revert: docs/CHANGELOG.md, 2026-12-01 (build sharing).

## The Community Arena (built 2026-12-01)

(2026-12-03: AI pilot entries, `ACRARENA`, one per player, flown by the player's own trained pilot:
`docs/AI-PILOT.md`. A player's entry replaces their shared builds in the arena list; share codes keep working.
**Since step 4 of AI pilot training (2026-12-03) the arena takes only AI pilot entries**, sent from GARAGE >
AI PILOT > SUBMIT with a written profile. UPLOAD (SHARE CODE) still gives a code that anyone can IMPORT, but it
no longer puts the build in the Community Arena. Builds shared before that stay in the arena until their player
submits an entry or uploads that build again, or the owner removes them. No share code shows in the arena or
its MAIL thread any more.)

Owner's plan, 2026-12-01: players UPLOAD builds through the owner's Cloudflare relay; the newest ones become a
**Community Arena** that ships with each update.

- **Where:** ARENA list (main menu) row **COMMUNITY ARENA** (between MoA ARENA and the Ex Arenas), and the hub's
  ARENA tab entry **COMMUNITY ARENA** (crossed out only when the list is empty and the game has no relay to ask).
- **Sub-arena style:** unranked, any build in any order, rematches any time. The list is newest first; the cursor
  starts on the newest build you haven't beaten. A beaten build shows **WON** (green) instead of CLG.
- **The pilot:** the older hard AI (ACR UTILITY, owner 2026-12-01), whatever SETTINGS > AI picks for the disc
  opponents; balanced sliders, no Human PLUS. The build's AC name, pilot name, parts, options and its whole CHANGE COLOR paint come along
  (SP-MODERN is taken off: the AI flies original controls). The emblem by name, as with IMPORT.
- **Profile text:** the build's share code, so a player can IMPORT it in BUILDS to try it.
- **No prizes** (no money, no parts). Your record: CHALLENGE / WIN / LOSE and BUILDS BEATEN on the ARENA list,
  kept in `community.toml` beside `arena.toml` (only codes still in the list are kept). NEW GAME clears it.
- **Refreshed each time it's opened (2026-12-03, docs/MODERATION.md):** opening COMMUNITY ARENA asks the relay for
  its current list (`GET /v1/community`) and keeps it on the PC (`community-list.txt`); the row says CHECKING
  meanwhile. Builds the owner took down leave every game this way. Offline: the last list fetched. Never fetched: the
  list built into this update (below). **Y: REPORT** on a build's profile hides it on this PC (`community-hidden.txt`)
  and tells the relay.
  100 entries at most, newest first, so when a new one comes in the oldest drops off. Duplicates (same player + same
  build id) were already replaced on the relay, so each player + build is in once.
- **Checks when the game starts:** every part must be in your import's part tables, options must fit the core's
  slots, and the build must pass the VS START check. Builds that fail are left out (the log says how many). This
  also covers a list made by a newer game version naming parts an older import lacks.
- **Netplay:** nothing new: entries are part numbers and names only, never disc data (rule of 2026-11-30).
- **Split screen co-op** works as in the other arenas (player 1's record only). The community build's per-part paint
  is used in its profile picture and in solo fights; in split screen co-op fights it wears its core's 4 colours.

- **Thank-you mail** (owner, 2026-12-03): once a day (the first start of the day) the list is compared with the
  builds already announced; new ones go into a new notice in MAIL's **COMMUNITY ARENA** thread (pilot name, AC name,
  share code and a picture of each build), with the NEW MAIL pop-up. The first notice lists every build already
  there. `ACR_COMM_MAIL_NOW=1` looks again on the same day (testing). Code: `mail_community_check` (`mail.c`),
  `arena_mail_community` (`arena.c`).

### How the list gets into an update

1. `.github/workflows/build.yml` job **community** runs `tools/community/fetch.sh` with the repository secret
   **`ACR_RELAY_ADMIN_KEY`** (the same value as the relay's `ADMIN_KEY`): `GET /v1/builds?latest=100`, the `player`
   lines dropped (the player id only matters to the relay; in a public list it would let someone replace that
   player's uploads), written to `data/community/arena.txt`.
2. Every build job (Windows, Linux, Android) downloads that one file before building, so all of them ship the same
   list; CMake builds it in (`cmake/acr_embed_text.cmake` -> `acr_community_list`).
3. No secret (a fork's pull request, or before it is set), the relay unreachable, or an odd answer: the repo's copy of
   `data/community/arena.txt` ships unchanged (a warning on the run). The build never fails over it.

4. **Daily refresh** (`.github/workflows/community-refresh.yml`, 13:17 UTC, or *Run workflow* by hand in the Actions
   tab): fetches the list and compares it with the one the latest update shipped (the `community-arena.txt` asset
   the Build uploads to the `desktop-latest` release). If the builds changed, it starts a **Build** on main, which
   publishes a game update (PC and Android). No new uploads: nothing happens. main is protected, so nothing is
   committed. Builds started by hand (*Run workflow* on Build) publish an update too.

**Owner, once:** GitHub repo → *Settings* → *Secrets and variables* → *Actions* → *New repository secret*, name
`ACR_RELAY_ADMIN_KEY`, value: the relay's `ADMIN_KEY`. The next build from main ships the list.

Testing:
- `ACR_COMMUNITY_FILE=list.txt` plays a list from a file instead of the built-in one.
- A local list: `ADMIN_KEY=<16+ chars> node relay/dev_server.mjs 8787`, upload builds (in the game with
  `ACR_RELAY=http://127.0.0.1:8787`, or `curl -X POST --data-binary @build.txt`), then
  `ACR_RELAY_URL=http://127.0.0.1:8787 ACR_RELAY_ADMIN_KEY=<key> tools/community/fetch.sh list.txt`.
- Code: `src/gen1/acr_gen1_community.{h,c}` (tests `tests/test_gen1_community.c`), the screens in
  `src/platform/sdl3/arena.c` (`is_comm`, `comm_*`), the paint in `main.c` (`arena_fight_paint`).
- Revert: docs/CHANGELOG.md, 2026-12-01 (Community Arena).

| Need | Status |
|---|---|
| A build as plain text that can travel | done: the `[build]` section above |
| Telling builds apart | done: the build's `id` |
| Telling players apart (for the duplicate rule) | done: `player` in `[builds]`; the relay replaces the older copy |
| A way to send it | done: UPLOAD / IMPORT above; the owner's list at update time |
| A pilot for each entry | done: the hard (utility) AI flying the uploaded parts; names from the build |
| Checks | done: parts in the import, options fit, VS START check; names cleaned like the save's |
| Netplay | nothing new: part numbers and names only, no disc data |

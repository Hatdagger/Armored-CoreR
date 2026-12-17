# Moderating community builds (built 2026-12-03)

Owner's ask, 2026-12-03: a simple way to take down or delete offensive community builds from a phone or PC, without
going through Cloudflare; a word filter on uploads; a REPORT button in the game; and the game reading the current
Community Arena list when its entry is opened, so a build taken down leaves games that already have it.

## The owner's page

**`https://acr-relay.surreal64.workers.dev/admin`**: bookmark it on the phone and the PC. Sign in with the relay's
owner key (the `ADMIN_KEY` set up for the Community Arena). "Remember on this device" keeps it in that browser only.
The key is never part of the page. 20 wrong keys from one home in an hour and that home waits an hour.

| Tab | What's there |
| --- | --- |
| REPORTED | builds players reported, most reports first (the red number is how many need a look) |
| IN ARENA | every build in the Community Arena (the newest 100 of them are the list) |
| WAITING | only while approval is on: new or changed uploads waiting for APPROVE |
| TAKEN DOWN | builds taken down by you, by reports, or by a ban (and why) |
| FILTERED | builds the word filter catches (usually after you add a word: builds already up leave the list) |
| CODE ONLY | builds shared by code: since 2026-12-03 only AI pilot entries go in the arena (docs/AI-PILOT.md). They can still be imported, so take down / ban / delete work on them too |
| ALL | everything, with a search box (AC, pilot or code) |
| BANS | banned uploaders; LIFT BAN brings their builds back |
| SETTINGS | approval on/off, reports needed, the word list, a "try a name" box, sign out |

Buttons on a build:
- **TAKE DOWN**: off the list for everyone, its share code stops working. Can be undone (PUT BACK).
- **IT'S FINE** / **KEEP IT (CLEAR REPORTS)**: stays up (or comes back); its reports so far stop counting, and the
  homes that already reported it can't report it again.
- **APPROVE** (approval on): into the arena.
- **RENAME** (added 2026-12-03): new AC and pilot names (letters, digits, space . ' -; 19 at most). The build keeps its
  code, its rank and players' WON marks. Players get the new names the next time they open COMMUNITY ARENA or import
  the code; the card shows "Renamed by you (was ...)". If the player uploads that build again, your names stay
  (relay column `renamed`). Renaming doesn't change whether it's taken down: PUT BACK does that.
- **BAN UPLOADER**: every build from that save is taken down; that save can never upload again, and its home
  (internet address) can't upload for 30 days.
- **REMOVE PICTURE** (ghost pilots, 2026-12-16; only on an AI pilot entry that brought one): the player's own emblem
  picture, shown at the top left of the card, is deleted; the entry stays (without an emblem) until its player
  submits again. Use TAKE DOWN or BAN as well if the picture was the problem and they might send it again.
- **DELETE**: gone for good, code and all.
- **Details**: the report reasons, parts and the build file.

Players see a change the next time they open COMMUNITY ARENA (or import a code); the update build's list
(`tools/community/fetch.sh`) leaves taken-down builds out too.

## Word filter

Checked on every quoted name in a build (AC name, pilot name, emblem):
- at **upload**: refused; the game says "A NAME IN THIS BUILD ISN'T ALLOWED. RENAME IT AND TRY AGAIN."
- when the **list is sent**: builds already up that hit a newly added word leave the list (FILTERED tab), and their
  codes stop working.

The list (SETTINGS) is one entry per line. A plain word matches a whole word (`cock` catches COCK, not COCKPIT). A
word ending in `*` matches anywhere: inside words and split by spaces (`fuck*`: MOTHERFUCKER, F U C K). Look-alike
digits and signs count as letters (`B1TCH` = BITCH, `$` = S, `@` = A), repeated letters too (FUUUCK). `#` lines are
notes. Until the owner saves a list, the relay's starter list (`DEFAULT_WORDS` in `relay/worker.js`) is used;
STARTER LIST puts it back in the box.

## Reports

- Game: a Community Arena build's profile, **Y (Triangle, Tab): REPORT**, then YES (NO is highlighted first). The
  build is hidden on that PC at once (`community-hidden.txt` beside the saves) and the relay is told.
- Relay: one report per home per build, 30 reports per home a day. When **REPORT LIMIT** different homes (SETTINGS,
  default 3) have reported a build, it's taken down until the owner looks (TAKEN DOWN tab, "by player reports").

## Approval (off unless the owner turns it on)

On: a new upload, or a changed re-upload, only joins the Community Arena after APPROVE. Builds already up when it was
turned on stay. Share codes still work between players either way (the word filter still applies to them).

## In the game: the list is fetched when COMMUNITY ARENA is opened

- `src/platform/sdl3/arena.c` (`comm_sync_*`): opening the entry (hub or ARENA list) asks the relay
  (`GET /v1/community`) on a thread (`net_relay.c`; Android through Relay.java as before). The row says CHECKING
  meanwhile. The answer is saved as `community-list.txt` and used from then on.
- Opened while the list is empty: "CHECKING FOR PLAYERS' BUILDS..." and the list opens by itself when it arrives.
- A new list is put in place only when no one has a Community Arena fight in hand (pick list, ladder or profile;
  split screen: both players). The cursor stays on the same build if it's still there.
- Offline: the last list fetched ("COULDN'T REACH THE SERVER: SHOWING THE LAST LIST."). Never fetched: the one built
  into the update.
- Online co-op: unchanged (the picker's fight is sent whole, so two PCs with different lists still match).
- Seen on screen 2026-12-03 (headless, 640x480, local relay): entry opened from an empty list and filled itself; a
  build taken down on the admin page left the open list; REPORT window, YES, the build gone and the message;
  offline, the cached list. Upload refusals were checked through the relay tests, not on screen.

## Relay API (owner routes, header `X-ACR-Admin`, JSON)

`GET check`, `GET stats`, `GET builds?view=reported|arena|waiting|hidden|filtered|all&q=&limit=&offset=`,
`GET builds/<code>`, `POST builds/<code>/hide|show|approve|delete|ban|nopicture`, `POST builds/<code>/rename` (`{ac, pilot}`), `GET bans`, `POST bans/<id>/lift`,
`GET|POST settings` (`words`, `report_limit`, `approval`), `POST test-name`. All under `/v1/admin/`.
Public: `GET /v1/community`, `POST /v1/builds/<code>/report`, `POST /v1/arena` (AI pilot entries,
`docs/AI-PILOT.md`). Tables added on first use: `reports`, `bans`, `settings`, `admin_fails`; new `builds`
columns `hidden`, `why`, `approved`, `cleared`, `renamed`, `kind` (`arena` = an AI pilot entry: marked
"AI PILOT (N fights)" on the page; rename / take down / ban as for builds), `emblem` (an AI pilot entry's own
emblem picture, base64; `picture` in the admin JSON; public `GET /v1/emblems/<code>` serves it only while the
entry is in the arena list).

## Relay updates

`.github/workflows/relay-deploy.yml` deploys `relay/worker.js` whenever it changes on main, once the repository has
the secret `CLOUDFLARE_API_TOKEN` (relay/README.md, "Updates without the dashboard"). Without it the workflow only
runs the relay tests; the code then has to be pasted into the dashboard as before (README step 4).

## Way back

docs/CHANGELOG.md, 2026-12-03 "Community build moderation".

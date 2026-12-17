# Sharing missions by code

Mission builder stage 4 (2026-12-10). Owner: "Let's make a mission builder tool that anyone can use and share",
"The goal is to be able to share it onto any other platform but the builder would only need to be available for
windows".

## For players

- **Sharing (builder, Windows).** Press **SHARE** under SAVE. The builder saves the mission first, sends the file to
  the relay, and shows a code like `K7QX-M2PD` next to the button. The code is also copied, so you can paste it in a
  message. Sharing the same file again (after changes) keeps the same code, and people who fetch it again get the
  new version.
- **Getting one (game, any platform).** Go to MISSION > MISSION SELECT > MY MISSIONS and press **X / Square**
  (F on a keyboard) for the MISSION HUB, then **X** again for the code keyboard. Type the code with the on-screen letters, or with a keyboard (Enter gets it). PASTE or Ctrl+V
  takes a code you copied. The mission is saved in the MY MISSIONS folder as `shared-<CODE>.toml` and the list opens
  on it. Fetching the same code again updates that file.
- A mission on its own map (made in the builder's MAP mode) is built from **your own** disc import. If it uses a
  disc you haven't imported, it shows greyed out and its briefing says which disc it needs.
- MY MISSIONS can now be opened when it is empty, so you can fetch your first mission.

## The MISSION HUB (2026-12-17)

Owner's pick from the coordinator's list ("Mod and mission sharing hub: browse, rate and download other players'
MY MISSIONS files in the game"), 2026-12-17.

- **Publishing (builder).** **PUBLISH** sits next to SHARE. It uploads the same way (same code, copied too), with
  `listed = 1` in the header, so the mission is also listed in the game's hub. Pressing SHARE again on that file
  takes it off the hub; its code keeps working. Missions shared before the hub are code-only until published.
- **Browsing (game, any platform).** MISSION > MISSION SELECT > MY MISSIONS, **X / Square** (F) opens the
  MISSION HUB:
  - LEFT / RIGHT: **NEW**, **TOP RATED**, **MOST PLAYED**. L1 / R1 (Q / E): pages of 20.
  - Each row: name, stars (five boxes, average rounded) and votes, plays (homes that got it), and STATUS: **GOT**
    (it's in your MY MISSIONS) or **NO DISC** (its map is on a disc your import lacks). Below: code, client, stars,
    win rule, units, READY TO FLY / NEEDS ... DISC / OWN MAP, age, and its first briefing page.
  - **A** gets it (as typing its code would: `shared-<CODE>.toml`), **Triangle** (Tab) rates one you have: 1-5
    stars, or **REPORT** (as a build's report: enough homes hide it until the owner looks). **X** still takes a
    code typed in. B goes back to the list.
- Votes use the save's player id (the one shared builds carry), so a vote can be changed. You can't rate your own
  mission (the sharer's id), at most 3 players of one home rate one mission, and a home has 200 votes a day.
- The owner's page shows a published mission as `MISSION (IN THE HUB, N downloads)`. Taking it down takes it off
  the hub. While APPROVAL is on, unapproved missions stay off the hub (like the Community Arena).

Relay: `GET /v1/missions?sort=new|top|played&page=N` (rows tab-separated: code, name, requester, map, own map,
stars x10, votes, downloads, days old, units, win, summary), `POST /v1/missions/<code>/rate` (`player=`, `stars=`).
TOP RATED sorts by `(votes x average + 9) / (votes + 3)` so a single 5 doesn't beat many 4s. New tables
`mission_ratings`, `mission_gets`; new columns `builds.listed`, `builds.downloads` (made on first use).
Game: `missions.c` (MS_HUB / MS_RATE, `hub_*`, `rate_*`), list parsing `acr_gen1_hub_parse` (acr_gen1_custom.c),
`missions_bind_player` (main.c). Builder: `publish_mission`, script command `publish`. Tests: `node relay/test.mjs`
(mission hub section), `test_gen1_missions` (`test_hub_parse`, PUBLISH header).

## What travels

Only the mission file: names, briefing text, positions, unit ids like `"50:3"`, perimeter boxes and `kit_` map
recipe lines. It never carries data from the discs. The upload adds a short header:

```
ACRMISSION 1
player = "<16 hex>"      the sharer's id (made once, kept in builder-player.txt; the relay keeps only a hash)
file = "<8 hex>"         a hash of the file's name: the same file shared again keeps its code
%%
<the mission file as saved>
```

The relay sends the header back without the `player` line.

## The relay (relay/worker.js)

- `POST /v1/missions` takes the body above, up to 32 KB, and answers `code=K7QX-M2PD` (with `replaced=1` for a
  re-share). `GET /v1/missions/<code>` returns it. `POST /v1/missions/<code>/report` reports it, like a build.
- Missions are rows of the builds table with kind `mission`. They are never in the Community Arena list, and
  `/v1/builds/<code>` never serves them (nor does `/v1/missions/<code>` serve a build).
- The same rules as shared builds apply: 100 uploads a day per home, bans, the word filter (on the mission's quoted
  texts: name, briefing...), and a mission is kept a year after it was last fetched. The owner's page lists them
  marked MISSION, by name, and can take them down.
- The relay updates itself when this reaches main (relay-deploy.yml). Nothing to set up.

## Code

- `src/gen1/acr_gen1_custom.{h,c}`: `acr_gen1_custom_share_write` (header + file), `acr_gen1_custom_share_file`
  (the file out of an answer), `acr_gen1_custom_user_check` (reads as MY MISSIONS would).
- Game: `src/platform/sdl3/missions.c` (MS_CODE / MS_GET screens, `code_poll`, `build_list` re-reads the list with
  the new file), `missions_key` for typing, called from `main.c`.
- Builder: `tools/mission_builder/main.c` `share_mission` / `share_poll`; it now links `net_relay.c` (system curl,
  as the game on Windows).
- Tests: `test_gen1_missions` (`test_share`), `node relay/test.mjs` (missions section).

## Testing without a screen

```
node relay/dev_server.mjs 8791 &
ACR_RELAY=http://127.0.0.1:8791 ACR_BUILDER_SCRIPT="map 4;unit 4:1;click 300 200;tool start;click 330 420;name T;share" \
  SDL_VIDEODRIVER=offscreen acr-mission-builder <import>
```

`share` in a builder script waits up to 20 s for the code (it is logged). In the game, `ACR_KEYS` can drive the
code keyboard (right/down moves, ok types).

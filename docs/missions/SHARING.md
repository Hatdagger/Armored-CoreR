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
  (F on a keyboard). Type the code with the on-screen letters, or with a keyboard (Enter gets it). PASTE or Ctrl+V
  takes a code you copied. The mission is saved in the MY MISSIONS folder as `shared-<CODE>.toml` and the list opens
  on it. Fetching the same code again updates that file.
- A mission on its own map (made in the builder's MAP mode) is built from **your own** disc import. If it uses a
  disc you haven't imported, it shows greyed out and its briefing says which disc it needs.
- MY MISSIONS can now be opened when it is empty, so you can fetch your first mission.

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

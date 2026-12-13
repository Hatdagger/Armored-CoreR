# Pre-fight intro

Added 2026-12-07 on the owner's ask, from a screen recording of a later
Armored Core's pre-fight sequence: a slow look at the stage with the match
card, each AC up close with its name, then READY / GO. The recording's
commentary is left out and the camera moves slower. Our own look (shell
font, the HUD's colour), not a copy of that game's screens.

## Where and when

- **Row:** SYSTEM > SETTINGS > GRAPHICS > **FIGHT INTRO**, ON (standard) / OFF.
  settings.toml `fight_intro`.
- **Fights:** the Arena (solo, split-screen co-op, two hubs online), VERSUS in
  split screen, and online VERSUS / co-op. Only the first round of a match.
  Not in missions (they have their own openings), Rogue Arena (many quick
  fights), AC TEST, SPAR, the VS rematch, or the community rankings' headless
  fights.
- **Online:** the host's row decides for both PCs (sent in the welcome
  packet, `net_match_info.intro`).
- **Big matches** (more than two ACs: online BIG MATCH versus, `--big N`):
  the team intro, below. The host's row decides (SEAT packet, net_party
  version 3). Not in a big match's co-op mission.
- **Skip:** A (boost) pressed anew, or the blade / weapon-switch button, any
  time after the first 0.4 s (so the A that started the fight can't skip
  it). Either player's press skips it for both, straight to READY.

## The shots (ms into the intro, `ACR_GEN1_INTRO_MS` = 14000)

| ms | Shot | On screen |
|---|---|---|
| 0-5000 | A slow glide over the field between the two ACs, off to one side and above them, looking at the AC across it, which sits a little below mid-screen. On a big field (Ocean Platform, 19000 apart) the glide covers only the last 3000 units, ending 2400 short of that AC, so it is big enough to see | The match card (upper part of the picture, clear of the AC) from 1.2 s to 4.85 s: mode, both names on their own lines with VS between, the stage |
| 5000-8500 | The opponent's AC (the one this view faces), low and in front, drifting round it | Name plate, amber tab |
| 8500-12000 | This view's own AC, the same way mirrored | Name plate: AC name, PILOT name, a tab in the HUD's colour |
| 12000-14000 | Wide from high behind the own AC, sinking toward the fight camera | The bars slide away over the last second |

Thin black bars top and bottom and "A: SKIP" (online / split screen:
"A: SKIP (EITHER PLAYER)") show for the whole intro. Then **READY**
(1 s, as before): the camera swings from wherever the intro stood (or was
skipped) round the own AC into the fight camera, and the HUD fades in with
it. **GO** hands every player the controls at once, as it always did.

Order (owner, 2026-12-07): opponent first, then the own AC, then the wide
shot into the fight. Split screen: each half plays its own intro, its
opponent first. The glide and the
wide shot are placed where the stage leaves them a clear view (main.c tries
both sides, three distances and four heights for the glide, seven angles and
three heights for the wide shot, against the stage's collision). A spot whose
eye has stage above it (a roof, a deck) while the ACs stand in the open loses
points, so on Ocean Platform the glide flies over the rig deck rather than
under it. At run time the eye is only pulled toward the look point when the
eye or the look point is under cover, and only clamped to a ceiling when the
look point is under one; it always stays 40 above the floor. Text is 12-24 HUD units (a 480-line grid), in
whole units, so it reads on a 4:3 CRT at 480p; long names shrink to fit.

## How it holds the fight

The intro is part of the match's clock, so both PCs agree on it: the first
round starts with `live_ms` at minus `rules.intro_ms` (below 0 = the intro),
held exactly as READY is (no controls, no clock, no computer pilots; the
world runs so ACs settle). `acr_gen1_match_step` reads the skip from the
shared controls (`acr_gen1_intro_skip`), so it lands on the same step on
both PCs and rollback replays it. Offline, main.c's own round clock does the
same. The computer pilots aren't stepped during the intro, so their opening
starts at READY as before. Replays and online builds: `ACR_REPLAY_RULES` 40
(a fight with the intro off plays out exactly as in 39).

Tests: `tests/test_rollback.c` "intro": controls held and the clock stopped,
an early press ignored, player 2's skip, GO, the full length, and two
machines over a bad network in step with a plain run.

## Code

- `src/gen1/acr_gen1_match.{h,c}`: `rules.intro_ms`, `ACR_GEN1_INTRO_MS`,
  `ACR_GEN1_INTRO_SKIP_MS`, `acr_gen1_intro_skip`.
- `src/platform/sdl3/fight_intro.{h,c}`: the shots, the READY swing, the overlay.
- `src/platform/sdl3/main.c`: where it is armed, names, the offline skip,
  shot placement, the HUD fade.
- `src/render/acr_render*.{h,c}`: `acr_hud_fade` (every HUD draw see-through
  by a factor); scaled HUD text sits a hair inside its glyph cell (no stray
  line from the next glyph).
- `src/platform/sdl3/net_link.{h,c}`: the host's row in the welcome packet.
- `src/platform/sdl3/settings.{h,c}`: the row.

## Testing aids

- `ACR_NO_INTRO=1`: no intro, whatever the row says (headless scripts).
- `ACR_INTRO_TEST=1` with `--test`: the first fight starts with the intro.
- `ACR_INTRO_AT=ms`: holds the intro at that moment (past 14000: that far
  into READY's swing; it swings from the intro's first frame then).

## Team intro (more than two ACs, 2026-12-13)

Owner: "If matches are larger than 1v1 we should change how intros are done
for each team". Same timing as above, but:

- The card's middle line is `8 ACS  FREE-FOR-ALL` or `12 ACS  4 TEAMS`; with
  two teams it reads TEAM 1 VS TEAM 2.
- The opponent close-up shows the facing team (the one with an AC nearest
  this view's team), the own close-up shows this view's team: the camera
  frames the team's middle and backs off by how far the team spreads.
- The plates read TEAM n with the team's pilots (up to 6, then `+n`); AI
  seats online are named AI 3, AI 4 ... by fighter.
- Big matches now start each team together in a line across the ring
  (700 apart, closer if a line would reach the next team) so a team fits
  one shot (`big_spawn`). Before, a team was spread over its share of the
  ring.
- Code: `intro_team_find` / `intro_team_names` (main.c), `own_r` / `foe_r` /
  `own_team` in `fight_intro_scene`, `teams` / `card_line` in
  `fight_intro_card`.
- Test: `ACR_INTRO_TEST=1 ACR_INTRO_AT=6500 ... --test --ai-vs-ai --big 12
  --teams 4`.

## Not done

- The disc's own READY / GO pictures (HUD sheet layer 3,
  docs/research/gen1-hud.md) are still drawn in the shell font.
- Emblems on the card and plates.

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "Pre-fight intro".

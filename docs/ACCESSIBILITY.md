# Accessibility (2026-12-17)

**Why.** Coordinator's pitch #8, picked by the owner on 2026-12-17 ("skip 9, do the rest"): colour-blind HUD options,
text size, aim assist strength and button remapping in every menu. Built so nothing here changes a fight's rules,
online fairness or what AI pilot training learns.

## Where

- **SYSTEM > SETTINGS > ACCESSIBILITY** (new page, between GRAPHICS and SOUND): COLOR VISION, TEXT, AIM ASSIST.
  Kept in `settings.toml` (`color_vision`, `text_style`, `aim_assist`); all three start off / standard.
- **SYSTEM > SETTINGS > CONTROLS > MENUS** (new fourth tab): the menu buttons.

## COLOR VISION (`src/render/acr_vision.c`)

Every colour drawn on the HUD grid (fight HUD, menus, text, tinted pictures) goes through one palette in the
renderers' HUD vertex helper (`src/render/acr_render_access.inc`, shared by the GL and GLES renderers).

| Option | What changes |
|---|---|
| STANDARD | nothing |
| RED-GREEN (protan / deutan) | greens become sky blue, reds a brighter vermilion: the green HUD and the red locks / low AP / bad values sit on the blue-orange axis |
| BLUE-YELLOW (tritan) | yellows become near white, cyans and blues pink |

Greys, near blacks and weak tints (HSV saturation under 0.40: the cream text, steel panels, dark glass) are left
alone so the menus keep their look. The 3D world is not touched. Works with HUD COLOR (that picks the HUD's
own colour first; the palette then applies to everything). The page shows a sample: the lock sight, AP digits,
LOCK, and the selected weapon / warning / blip-above / low AP colours.

## TEXT (`text_quads` in `src/render/acr_render_access.inc`)

| Option | What changes |
|---|---|
| STANDARD | the 8x8 font as always |
| BOLD | each glyph drawn twice one font pixel apart, over a dark drop shadow |
| LARGE | an eighth bigger (grown from the cell's middle), half a pixel bolder, shadowed |

The advance stays 1 cell, so no layout moves (4:3 480p stays the target). Text drawn under 8 HUD units (the hub's
small print, tab strips) is left as drawn: bold strokes smear letters that small. A true text *size* (bigger
cells) would need every screen's layout redone; not done.

## AIM ASSIST (`src/platform/sdl3/aim_assist.c`, `acr_gen1_battle_aim_info`)

OFF (standard), LOW, MEDIUM, HIGH. When the FCS target is near the current weapon's lock box but off its middle,
the view is eased toward it: the pull is written into the pad's turn / tilt bytes as a Dual Analog right stick
pushed part way (40 / 60 / 80 of 127 at most, so never faster than the AC's own turn; the sim's turn curve makes
80 about half speed). Reach: 150 / 200 / 260 % of the box's half size; nothing inside the middle 20 % (no jitter),
nothing past the sight's range. A blade (no box) uses a stand-in box of 200 x 150.

Rules:
- **Never online** (`g_net`): every online fight, whatever the setting. Online versus stays fair with no host setting needed.
- **Never in split-screen versus** (two people against each other on one PC). Split-screen co-op against the AI gets it.
- **Never while AI pilot training records the fight** (`ai_pilot_recording`), so a trained pilot only learns the player's hands.
- Never for modern-controls pilots (their right stick is the turn already) or computer-flown fighters.
- Only an axis the player isn't steering is pulled: turning or tilting yourself always wins; levelling (look 2) is left alone.
- It is input, applied before the input is stored in a replay or sent, so replays play back the same.

Testing aid: `ACR_AIM_LOG=1` logs the target's angles and the pull twice a second. Tests: `tests/test_access.c`
(palettes, assist rules), `tests/test_gen1_battle.c` (the pull through the real sim halves the aim error).

## MENUS tab (`controls_menu_pad` / `controls_menu_key`, `src/platform/sdl3/controls.c`)

Each row: OK, BACK, PREVIOUS TAB, NEXT TAB, INFO / SPECS, EXTRA, with its pad button and its key. Press A on a
row, then a pad button or a key; one already used swaps with the row's old one, so every action always has a
button and a key. Fixed so nobody can lock themselves out: the d-pad, sticks and arrow keys move, **Enter is
always OK and Esc always BACK**, Start / Back keep their jobs. WASD still move unless a menu action takes the key.
Kept in `controls.toml` (`menu_pad_ok`, `menu_key_ok`, ...); a file with a doubled button or key loads the
standard table. Button hints printed on screens ("A FITS THE PART", "B BACK") still name the standard buttons.

## Way back

Revert the merge commit (`git revert -m 1 <merge>`). Saves are untouched; the new `settings.toml` and
`controls.toml` lines are ignored by older builds. To drop one part only:
- COLOR VISION / TEXT: `acr_hud_set_vision(0)` / `acr_hud_set_text_style(0)` in main.c (or remove the calls).
- AIM ASSIST: remove the block marked AIM ASSIST in main.c's fight loop.
- MENUS tab: restore the old `key_action` / `button_action` switch in main.c (in the PR diff).

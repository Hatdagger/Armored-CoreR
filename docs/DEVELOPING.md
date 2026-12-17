# Armored-CoreR: the full details

The front page ([README](../README.md)) is the short version. Everything else lives here:
bug reports, project status, building from source, disc import, the test build, the full
controls table, garage and settings details, Rogue Arena rules, custom maps and links.

## Found a problem?

Open an issue on the [Issues](https://github.com/Hatdagger/armored-corer/issues) page. Say which build you have
(it's shown on SYSTEM → SETTINGS → UPDATES), your system (Windows, Linux, Steam Deck, Android) and what you were
doing.

## Status

Matching the feel of the Gen 1 games. The arenas, garage, Rogue Arena and network play work; most missions
still use stand-in rules.

| Part | State |
| --- | --- |
| Core: fixed-point math, fixed-step clock, small memory budget | done |
| Disc importer (`acr-import`) for Master of Arena | works on a real disc |
| Window and input shell (SDL3) | first version |
| Gen 1 timing: 22.0 logic steps a second, measured from MoA | done |
| Part stats exported as readable files (187 parts incl. optional parts) | done |
| Gen 1 compile (parts -> AC stats), checked against the game | done |
| Gen 1 fitting rules (what makes an AC legal) | done |
| Gen 1 movement: walk, strafe, turn, boost, rise, landing, energy, at the game's own 22 ticks a second at any step rate | second version |
| AC graphics | real models from your disc: parts on the skeleton, joint animations, your colours (PS1-style lighting) |
| Arenas: Green Silo and Ocean Platform from your disc, with the game's own wall and floor rules | first version |
| Weapon effects: muzzle flashes, shots by weapon type, missile smoke trails, hits, explosions, an AC's blast, from the game's own pictures | first version |
| Lock-on, guns, missiles (lock cursor, volleys, flight, giving up), blade, interceptor, damage: following the AC1Recomp fork's mapping of the game code | first version |
| Two players on one machine (split screen) | first version |
| Renderer: OpenGL 2.1, PS1-style lighting and fog, native resolution | first version |
| Computer opponent (AI presets, AI against AI) | first version |
| Online: 1v1 and co-op with rollback, over LAN, direct IP, or the internet with mission-briefing codes | first version |
| Rogue Arena: 19 + 1 ladder, prizes, ghosts (from the AC1Recomp fork) | first version |
| Missions: Master of Arena's 20 and Project Phantasma's 17 from your discs, on their own maps with their units | first version |
| Saved builds, build sharing by code, Community Arena | first version |
| Online: open lobbies through a relay (matches stay peer to peer) | first version |
| Updates from inside the game (Windows, Linux, Android) | first version |

## Building

```
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

The window shell needs SDL3 and downloads it on the first build. To build only
the core, tools and tests, add `-DACR_BUILD_GAME=OFF`.

### Changelog notes

Each pull request adds one note file to `docs/changelog.d/` and leaves
`docs/CHANGELOG.md` alone, so PRs no longer conflict with each other every time
main moves. `python3 tools/changelog/changelog.py new "Title"` writes the note
(add `--gen2` for a Gen 2 PR). At release time `changelog.py assemble` moves the
notes into `docs/CHANGELOG.md`. The rules are in
[docs/changelog.d/README.md](changelog.d/README.md).

## Importing your disc

Re-import after updating to this version: Project Phantasma's 17 missions (its maps, units
and briefings) are imported once both discs are in. Before that, Ocean Platform's sea and Garden
Plaza's grass now reach the horizon (`far.obj`). Before that, the stages gained the game's own
stage lights (an older import keeps one fixed light). Before that, Rogue Arena needed the game's
arena opponents (`arena/`), the fight sounds need the game's shared fight
bank (`sfx/`; without it fights are silent) and the weapon effects need the
game's effect pictures (`fx/`; without them shots draw as plain glows).
`ACR_SFX_VOLUME=0..100` sets the sounds' volume (70 by default, 0 turns them off).
Before that, Green Silo gained its sky (stars behind the arches). Before that, the arenas gained the
game's own collision data (`collision.txt`), so walls and floors follow
the game's rules (an older import keeps the stand-in rules). Before that: the animation sets now carry
the game's aim tables (the gun arm, waist and back units follow the
target), the blade's attack and charge drain were swapped in older
imports, and missiles, cores and legs gained fields the fight now uses.
Without a re-import the game still runs; the AC just doesn't aim.

```
build/acr-import "Armored Core - Master of Arena (USA) (Disc 1).cue" Data/moa
```

This copies every file off the disc into `Data/moa/disc/`, unpacks the
game's `.T` archives into folders of numbered entries, and writes every part
(including optional parts) as a readable file in `Data/moa/parts/`, sorted by
type: `legs/humanoid`, `back/missile`, `option` and so on. The garage's
own part models (every part, FCS and options included) go to
`Data/moa/models/menu/`.

## Test build

1. Import your disc, any of these ways (it goes into a folder called
   `import` next to the program, once):
   - start `armored-corer` and drag your disc's `.cue` or `.bin` onto its
     window;
   - drop the `.cue` or `.bin` onto `armored-corer` or `acr-import` in your
     file manager (Windows Explorer, or Dolphin on the Steam Deck);
   - from a terminal: `acr-import "your disc.cue"`.
2. Run `armored-corer`. You fly Master of Arena's starting AC. Try other
   parts with `--legs N`, `--booster N`, `--core N`, `--arms N`, `--gen N`
   (Master of Arena part numbers, as in the part file names); `--back N`
   picks the back weapon.
   The test build runs 60 steps a second (Back / T cycles 22, 30, 45, 60).
   At every rate the game's rules run 22 times a second, as on the PS1, so
   walking, boosting, rising, falling, turning and energy all play at the
   game's pace; faster rates only draw the AC more smoothly between ticks.
   X / B and Y / G cycle the booster and generator.
   `--ai sniper` (or any preset) starts with a computer opponent;
   `--ai-file my-pilot.toml` loads your own profile (see `docs/AI.md`);
   `--ai-vs-ai` puts player 1 on autopilot too. With an AI opponent the
   round is two minutes, as in VS.
   `--rank-fight CODE CODE` / `--rank-pairs FILE` fight Community Arena builds
   against each other with no menus and print the results; `--ranker` opens the
   ACR Ranker (`docs/RANKINGS.md`).

The controller buttons for boost, fire, switch weapon, blade, strafe and
view tilt can be changed on **SYSTEM > SETTINGS > CONTROLS** (pick a row, then
press the button you want; a button already in use swaps places). Moving
and turning stay on the left stick / d-pad; Start and Back keep their jobs.
Left / right on that page switches to the **KEYS+MOUSE** tab, where every
key in the table below (moving and turning included) can be changed the
same way, and each row can also take a mouse button (click it while the
row waits; Delete clears it; the wheel only on switch weapon, blade and
switch target). The arrow keys always move and turn, and Esc, Enter,
Backspace, Delete, the F and number keys and the test keys (R, T, B, G, C,
L, H) keep their jobs. **MOUSE AIM** (on as standard) lets the mouse turn
the AC and tilt the view, **MOUSE SPEED** (1-10) and **MOUSE Y** (normal /
inverted) tune it: see `docs/KEYBOARD-MOUSE.md`. Both mappings are saved
in `controls.toml` beside the save. The keyboard column below is the
standard layout.

**P1 STICKS / P2 STICKS** on the controller tab pick each player's stick
scheme: **CLASSIC** (as below, as on the disc) or **DUAL ANALOG**: the left
stick walks forward / back and strafes, the right stick turns and tilts the
view, each by how far it is pushed. A full push is exactly AC1's speed, so
it is never faster than CLASSIC, only finer. The d-pad and the strafe / tilt
buttons still work as a full push. Details: `docs/DUAL-ANALOG.md`.

**GARAGE > PERFORMANCE** shows the AC's ratings as Master of Arena works
them out (offensive, defensive, stability, mobility, support, OVERALL) and
its GRADE: 25,000+ SUPERFINE, 20,000+ GREAT, 15,000+ FINE, 10,000+ OK,
else POOR.

**GARAGE > OPTIONAL PARTS** fits and removes optional parts, with each
one's slots, the disc's description and its model. **GARAGE > CHANGE
COLOR > EDIT COLOR** paints the head, core, arms and legs (four colours
each; GENERAL paints them all; DEFAULT goes back to the game's colours):
up / down picks R, G or B, left / right changes it (LB / RB by 2),
Y / Tab the next colour, A keeps, B cancels.

**SYSTEM > SETTINGS > VIDEO** (fullscreen, window size, fight HUD 4:3 /
wide, smooth or stepped animation, and for speed: 3D RESOLUTION, ANTI-ALIASING and
FRAME RATE, see [PERFORMANCE](PERFORMANCE.md)), **GRAPHICS** (optional lighting and
effects, all off as standard, see [GRAPHICS](GRAPHICS.md)) and **AUDIO** (fight and menu sound
volume) are saved in `settings.toml` beside the save.

| Action | Controller | Keyboard |
| --- | --- | --- |
| Walk forward / back | left stick or d-pad up / down | W / S |
| Turn | left stick or d-pad left / right | mouse left / right, Q / E, arrow keys |
| Strafe | LB / RB (or right stick) | A / D |
| Boost (with a direction) / rise (alone) | A or RT | Space |
| Fire | X | left click or F |
| Switch weapon (rifle, missile, blade) | Y | mouse wheel or Tab |
| Next booster / generator / back weapon / legs | Back + X / Y / B / RB | B / G / C / L |
| Human PLUS on/off | Back + A | H |
| Two players, split screen | Back + LB | F2 |
| Opponent: still target, then AI BALANCED, AGGRESSOR, SNIPER, DUELIST, EVASIVE | Back + d-pad up | F4 |
| Arena: Green Silo, Ocean Platform, open test floor | Back + d-pad left | F7 |
| Test boundary for out of area (on / off) | Back + d-pad right | F8 |
| AI against AI (player 1 on autopilot, to watch) | Back + d-pad down | F6 |
| Landing pause: guess / landing animation's length (test) | Back + R3 | F3 |
| Switch target (2+ enemies in the sight; with one gun or missile, weapon switch does it too) | Back (tap) | middle click or X |
| Tilt the view up / down (both: level) | LT / RT | mouse forward / back, Page Up / Page Down |
| Blade (its own button) | B | right click or V |
| Change step rate (22, 30, 45, 60 steps a second; same game pace) | | T |
| Reset | Start | R |
| Hide help | | F1 |

Netplay (1v1, or co-op against 1 or 2 AI, over the network, with
rollback): **NETWORK** on the main menu, or `host-match.bat` (`host-coop.bat` for
co-op) on one PC and `join-match.bat` on the other (or `--host` / `--join
ADDRESS`). Both PCs need the same disc imported. Details: `docs/NETPLAY.md`.

Two players: player 2 uses the second controller (or the only one, leaving
player 1 the keyboard). Both fly the same build; the match ends when one
AC's AP reaches 0 or the time runs out, and Start starts the next.

### Testing with no screen

`tools/headless/shot.sh` runs one copy with SDL's offscreen video and Mesa's software GL, feeds it
`ACR_KEYS` and saves one picture (`ACR_SHOT`); `tools/headless/pair.sh` links two copies over 127.0.0.1
(`--host` / `--join`) for the hub invites. Both scripts explain their arguments at the top. `2ok`,
`2left`... are player 2's presses (split screen).

## Rogue Arena

Main menu -> **ROGUE ARENA**. One AC, one life, 19 rivals from the
game's own arenas. You start at rank 20 with a random AC and 0 P. Each win
pays 1 P and opens a prize screen (pick a part, an upgrade, PASS for +1 P,
or RE-ROLL once for 1 P). At the hub: NEXT BATTLE, SWAP PARTS (saved
prizes), STAGE, GARAGE. One loss ends the run: RETRY ARENA keeps the same
ladder and leaves your old AC on it as a ghost to beat. Reach rank 1 to
clear it. Esc twice in a fight gives up. Same keys as the garage (arrows /
WASD, Enter, Esc; Q / E or LB / RB pick a random stage). Tab / Triangle
on a prize or a saved part shows its PART SPECS against what you have
fitted.

## Custom maps

Maps can be built in Tinkercad: export as .OBJ, drag the zip onto
`tools/maps/play-tinkercad-map.bat`, and AC TEST opens on it. Size, colours
for the two starts and limits: [docs/MAPS.md](MAPS.md).

## More

- [Roadmap](ROADMAP.md)
- [Design notes](DESIGN.md)
- [Story map](STORY.md): the Gen 1 campaign, arcs and endings, with diagrams
- [Ghost rivals and dynamic missions](GHOSTS.md)
- [Missions](MISSIONS.md): ideas, mockup sorties, progress
- [Rogue Arena co-op](ROGUE-ARENA-COOP.md)
- [Full design plan](https://claude.ai/artifact/PAAEo6cvjUi7qxFQqSGPrf)
- [Dual Analog controls](DUAL-ANALOG.md). Analog control feel inspired by
  VanLaser's True Analogs patches for Armored Core
  ([analog-controls-for-armored-core-ps2](https://github.com/VanLaser/analog-controls-for-armored-core-ps2)).
- [Recomp research](research/recomp/README.md): the mapping notes from
  the retired AC1Recomp fork, the main source for the Gen 1 rules (own
  code kept from it: [`reference/`](../reference/README.md))

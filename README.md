# Armored-CoreR

[![Latest release](https://img.shields.io/github/v/release/Hatdagger/armored-corer?label=release)](https://github.com/Hatdagger/armored-corer/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/Hatdagger/armored-corer/total)](https://github.com/Hatdagger/armored-corer/releases)
[![Stars](https://img.shields.io/github/stars/Hatdagger/armored-corer?style=flat)](https://github.com/Hatdagger/armored-corer/stargazers)

An original game engine that plays like the Gen 1 Armored Core games (Armored Core,
Project Phantasma, Master of Arena), built to run smoothly on low-spec PCs and
handhelds.

**No game data is included.** You import it from your own discs.

## How to play

### What you need
- **Armored Core: Master of Arena** (USA, SLUS-01030), disc 1, as a disc image: the **.bin** (with its
  .cue on PC). **Required.** The parts, ACs, arenas, sounds and Master of Arena's missions come from it.
- **Armored Core: Project Phantasma** (USA, SLUS-00670), as a .bin. **Optional.** It adds the Phantasma
  arena and its 17 missions.
- About **1 GB free** for the import (Android needs about 1 GB more while it imports).
- A **controller** is recommended. Keyboard works on PC; Android has no touch controls yet.

Rip the discs from your own copies. No game data comes with Armored-CoreR.

### Download
Get the newest build from the **Releases** page:

| System | File |
| --- | --- |
| Windows | `armored-corer-windows-x64.zip`: unzip it anywhere |
| Linux / Steam Deck | `armored-corer-linux-x64.tar.gz`: unpack it anywhere |
| Android (arm64) | `armored-corer-android.apk`: open it on the device and allow installing it |

### First start
1. **PC:** start `armored-corer` (`armored-corer.exe` on Windows) and drag your Master of Arena `.cue` or
   `.bin` onto its window. You can also drop it onto the program in your file manager.
   **Android:** start the app, press **A** (or tap the screen) and pick the Master of Arena **.bin**.
2. Wait a minute or two while it imports. On PC the import goes into an `import` folder next to the game;
   on Android it is kept inside the app. The disc image isn't needed again.
3. **To add Project Phantasma:** open **ARENA → PP ARENA** and press A ("ADD PROJECT PHANTASMA
   DISC"), or use **SYSTEM → SETTINGS → RE-IMPORT DISC**, then pick its .bin.

### Updating
The game updates itself from **SYSTEM → SETTINGS → UPDATES**. Your saves and import are kept, and if an
update needs more from your disc it reads it by itself on the next start.

**On PC with v0.3.1 or older:** those builds can't update themselves. Download the newest release once and
unpack it **over your existing game folder**, replacing the files. Don't delete the folder: your import is
inside it. After that, updating from inside the game works. Android is not affected.

### What there is to play
This is mostly an **arena demo**:
- **ARENA:** Project Phantasma's ladder (**PP ARENA**), Master of Arena's (**MoA ARENA**, **MoA SUB-ARENA** and
  its Ex Arenas) and the **COMMUNITY ARENA**: builds other players have shared, flown by a harder AI. You climb
  the ranked ladders from the bottom, one rank at a time.
- **GARAGE / PARTS SHOP:** build and paint your AC. On **ASSEMBLY**, **X** (Square / F) opens **BUILDS**: save
  several ACs, load them back, rename, sort and file them in folders. Builds share your parts. **UPLOAD** gives
  a build a share code; **IMPORT** adds someone else's by its code ([docs/BUILDS.md](docs/BUILDS.md)).
- **ROGUE ARENA:** a run of fights with parts as prizes.
- **NETWORK:** split screen, LAN and online, versus and co-op. Online has a list of **open lobbies**, or you can
  join a friend with a mission-briefing code. Matches are peer to peer.
- **MISSIONS:** every disc mission loads. Master of Arena's **Eliminate Fugitive** and **Destroy Giant Tank** play
  their real rules (from their mission specs); the others use simpler stand-in rules for now.

Buttons can be changed on **SYSTEM → SETTINGS → CONTROLS**, and each player can switch their sticks from
CLASSIC to **DUAL ANALOG** there (left stick walks and strafes, right stick turns and tilts, by how far you push).
More for Android in `docs/ANDROID.md`.

### Found a problem?
Open an issue on the [Issues](https://github.com/Hatdagger/armored-corer/issues) page. Say which build you have
(it's shown on SYSTEM → SETTINGS → UPDATES), your system (Windows, Linux, Steam Deck, Android) and what you were
doing.

## Current goal

A Master of Arena style gameplay loop with arenas and online play.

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

The controller buttons for boost, fire, switch weapon, blade, strafe and
view tilt can be changed on **SYSTEM > SETTINGS > CONTROLS** (pick a row, then
press the button you want; a button already in use swaps places). Moving
and turning stay on the left stick / d-pad; Start and Back keep their jobs.
Left / right on that page switches to the **KEYBOARD** tab, where every
key in the table below (moving and turning included) can be changed the
same way; the arrow keys always move and turn, and Esc, Enter, Backspace,
the F and number keys and the test keys (R, T, B, G, C, L, H) keep their
jobs. Both mappings are saved in `controls.toml` beside the save. The
keyboard column below is the standard layout.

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
wide, smooth or stepped animation) and **AUDIO** (fight and menu sound
volume) are saved in `settings.toml` beside the save.

| Action | Controller | Keyboard |
| --- | --- | --- |
| Walk forward / back | left stick or d-pad up / down | W / S |
| Turn | left stick or d-pad left / right | A / D |
| Strafe | LB / RB (or right stick) | Q / E |
| Boost (with a direction) / rise (alone) | A or RT | Space |
| Fire | X | F |
| Switch weapon (rifle, missile, blade) | Y | Tab |
| Next booster / generator / back weapon / legs | Back + X / Y / B / RB | B / G / C / L |
| Human PLUS on/off | Back + A | H |
| Two players, split screen | Back + LB | F2 |
| Opponent: still target, then AI BALANCED, AGGRESSOR, SNIPER, DUELIST, EVASIVE | Back + d-pad up | F4 |
| Arena: Green Silo, Ocean Platform, open test floor | Back + d-pad left | F7 |
| Test boundary for out of area (on / off) | Back + d-pad right | F8 |
| AI against AI (player 1 on autopilot, to watch) | Back + d-pad down | F6 |
| Landing pause: guess / landing animation's length (test) | Back + R3 | F3 |
| Switch target (2+ enemies in the sight; with one gun or missile, weapon switch does it too) | Back (tap) | X |
| Tilt the view up / down (both: level) | LT / RT | Page Up / Page Down |
| Blade (its own button) | B | V |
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

## Arena

Main menu -> **ARENA**. The ranked ladders, fought with your own garage AC:

- **PP ARENA:** Project Phantasma's 49 + 1 (needs the Phantasma disc).
- **MoA SUB-ARENA** and **MoA ARENA:** Master of Arena's main ladder (ranks 50-16, then 15-1). The sub arena
  is unranked: fight anyone above you there, in any order. Nine-Ball can be fought in the MoA ARENA.
- **Ex Arenas:** they open as you climb (four of them need a specific leg type).
- **COMMUNITY ARENA:** builds players have shared, newest first, any order. No prizes; it's refreshed with each
  update. A build's profile shows its share code, so you can IMPORT it in BUILDS.

On a ranked ladder only the rank just above you can be challenged. A win moves you up one rank and pays the
prize money the first time; some opponents give a part. Whoever you beat drops to just below you, marked
**DEFEATED**, and can be fought again for fun (no rank change, no prize). There is no timer: a fight runs until
one side is down or out of the area. Giving up (Esc twice, or Back + Start) is a loss. After a fight you pick
**END**, **RETRY** or, after a win, **NEXT**. STAGE is on the arena list. Rules: `docs/ARENA.md`.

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
for the two starts and limits: [docs/MAPS.md](docs/MAPS.md).

## More

- [Roadmap](docs/ROADMAP.md)
- [Design notes](docs/DESIGN.md)
- [Story map](docs/STORY.md): the Gen 1 campaign, arcs and endings, with diagrams
- [Ghost rivals and dynamic missions](docs/GHOSTS.md)
- [Missions](docs/MISSIONS.md): ideas, mockup sorties, progress
- [Rogue Arena co-op](docs/ROGUE-ARENA-COOP.md)
- [Full design plan](https://claude.ai/artifact/PAAEo6cvjUi7qxFQqSGPrf)
- [Dual Analog controls](docs/DUAL-ANALOG.md). Analog control feel inspired by
  VanLaser's True Analogs patches for Armored Core
  ([analog-controls-for-armored-core-ps2](https://github.com/VanLaser/analog-controls-for-armored-core-ps2)).
- [Recomp research](docs/research/recomp/README.md): the mapping notes from
  the retired AC1Recomp fork, the main source for the Gen 1 rules (own
  code kept from it: [`reference/`](reference/README.md))

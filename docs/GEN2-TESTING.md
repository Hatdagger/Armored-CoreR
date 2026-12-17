# Gen 2 tester's guide

How to get a Gen 2 test build, import Armored Core 2, and try each Gen 2 mode: where it is, what to press, and what
to expect. For players, not programmers. The rules for Gen 2 code are in `docs/GEN2-GATE.md`.

A readable copy of this guide lives in the project as a doc; keep the two in step when a Gen 2 mode or button changes.

## 1. Get the Gen 2 build

Gen 2 builds are private test builds. They are never on the Releases page, only on GitHub's Actions pages, and you
must be signed in to GitHub to download them.

1. Open the repo's Actions page for `main` and pick the newest run with a green tick.
2. Scroll to **Artifacts** at the bottom of the run page.
3. Download the one for your device:

| Device | Artifact | Inside |
| --- | --- | --- |
| Android (Retroid Pocket 5) | `armored-corer-android-gen2` | A zip with the "ACR Gen 2" APK |
| Windows PC | `armored-corer-windows-x64-gen2` | A zip with the game folder |

- **Android:** unzip and install the APK. ACR Gen 2 is its own app beside the normal ACR, with its own imports and
  saves.
- **Windows:** unzip into a new, empty folder of its own. The Gen 2 PC build keeps its import and saves next to the
  .exe.
- The in-app updater does nothing in Gen 2 builds. To update, install the newer APK over the old one, or unzip the
  newer zip over the old folder.

## 2. First run: import the discs

1. Import Master of Arena first, as in the normal app.
2. **SYSTEM > SETTINGS > RE-IMPORT DISC** and pick your Armored Core 2 disc image.
3. Wait for it to finish. The AC2 import is large (the shop alone is about 110 MB).
4. Optional: RE-IMPORT DISC again with an Armored Core 2: Another Age disc. It adds AA's 23 new parts to the Gen 2
   shop, marked "(AA)" after AC2's parts, says "ANOTHER AGE'S NEW PARTS IMPORTED" and closes the game.

**Re-import AC2 after every new Gen 2 build.** Most Gen 2 work (HUD, extensions, arena Ravens, stage collision, AC2
VS stages, emblems) is written by the importer, so an old import hides it.

## 3. Controls in a Gen 2 AC

AC2's own default pad is ACR's CLASSIC layout plus two buttons. Pick the layout under SYSTEM > SETTINGS > CONTROLS.

| Action | CLASSIC | DUAL ANALOG | Keyboard |
| --- | --- | --- | --- |
| Move, turn, strafe, look, fire, boost, blade, change weapon | As in Gen 1 CLASSIC (AC2's pad) | As in Gen 1 | As on the CONTROLS page |
| **Over boost** | R3 | L3 | F12 |
| **Extension** | L3 | Y (top face button) | Z |

## 4. The Gen 2 modes

All under GARAGE in a Gen 2 build: GEN 2 GARAGE, GEN 2 TEST, AC2 ARENA. Start with the garage: the other modes fly
the AC you build there.

### GEN 2 GARAGE

**Where:** GARAGE > GEN 2 GARAGE. **Do:** buy AC2 parts and fit them. A new Gen 2 garage starts with the test AC and
0 credits, every part unlocked (AC2's real starting parts and credits aren't decoded yet). **Expect:** AC2's fitting
rules (legs and core weight, energy drain against the generator, no arm weapons on weapon arms, no booster on
caterpillar or hover legs). Gen 2 garage and credits are separate from Gen 1's (`gen2-garage.toml`). The EMBLEM
page picks a preset emblem, drawn on the AC's shoulder.

### GEN 2 TEST

**Where:** GARAGE > GEN 2 TEST; opens on AC2's first arena stage. **Settings:** SYSTEM > SETTINGS > TEST OPPONENT:
GEN 2 PILOT is what you fly (GEN 2 GARAGE AC, YOUR AC = your Gen 1 AC, or an AC2 Raven's AC); GEN 2 OPPONENT is the
AI's AC.

| Pad | Keyboard | Does |
| --- | --- | --- |
| BACK + D-pad left | F7 | Next AC2 arena stage (8) |
| BACK + RB | ] | Next AC2 opponent |
| BACK + X (left face button) | [ | Previous AC2 opponent |

**Expect:** AC2 movement, over boost, jumping, AC2 animations (an idle loop after about 30 s untouched), and an
opponent using AC2's blade lunge, shields and special moves.

### AC2 ARENA

**Where:** GARAGE > AC2 ARENA. **Do:** you start at rank 50 and can challenge only the Raven one rank above; pick one
of the 8 AC2 arena stages. **Expect:** a win swaps ranks, a first win pays AC2's prize, a beaten Raven can't be
fought again. Damage and heat use AC2's arena rates (x3.6 damage, x2.6 heat). You fly your Gen 2 garage AC (unless
GEN 2 PILOT is YOUR AC), an AC that fails AC2's fitting check can't sortie, and prizes go to the Gen 2 garage
credits.

### Split-screen VERSUS

**Where:** MULTIPLAYER > SPLIT SCREEN. **Do:** each player builds an AC in their own GARAGE > GEN 2 GARAGE and checks
its AC DATA page says VERSUS AC: GEN 2; then VERSUS on one screen, READY on the other. **Expect:** 14 AC2 VS stages
(AC2 VS MAP 1-6 and AC2 VS ARENA 1-8, our names); on VS MAP 1 you drop in from high up. Gen 2 against Gen 1 is meant
to be lopsided.

### Online VERSUS

**Where:** MULTIPLAYER > NETWORK, as for a Gen 1 online match. **Do:** each player sets GEN 2 GARAGE > AC DATA >
VERSUS AC to GEN 2. Both devices need the same Armored Core 2 import and the same Master of Arena import, and both
must run Gen 2 builds of the same version. **Expect:** AC2 movement, weapons and HUD for each Gen 2 player; the AC2 VS
stages are in the online stage list. If the imports differ, the game says "THE TWO PCS BUILD DIFFERENT GEN 2 ACS".

### Extensions (PR #449)

Fit an extension part in the GEN 2 GARAGE, then press the extension button in any mode. Back and dive boosters push
for energy, relation missiles fire with your missiles, anti-missile pods (BRM-02, BRM-04) shoot at incoming missiles.
The HUD shows the extension at the bottom right.

## 5. Known gaps

- No 3D preview in the Gen 2 garage. Extension fitting (TP) isn't checked.
- Extension pods open instantly and sit in a best-guess spot; boosters have no flame or sound yet.
- In split screen, player 2's AC name on the HUD is blank.
- AC2 ladder standings save with the Gen 1 arena save; credits with the Gen 2 garage save.

## 6. Reporting a problem

Say: device and which Actions run you downloaded; whether you re-imported AC2 after installing it; the mode, stage,
your AC's parts and the opponent; what you pressed, what happened, and what AC2 does instead. A screenshot or short
video helps.

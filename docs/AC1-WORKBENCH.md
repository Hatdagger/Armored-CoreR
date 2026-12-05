# AC1 workbench (the owner's private tool)

Owner's request, 2026-12-04: make Armored Core (AC1)'s 15 ranked Ravens playable. The owner builds each Raven's AC
and pilots it; his piloting becomes that Raven's AI (the AI pilot recorder and analyzer, `docs/AI-PILOT.md`). When
they are done, everything goes out as one file, ships with the game, and the real AC1 arena is built from it.
Background: `docs/ARENA-AC1.md`.

Code: `src/platform/sdl3/ac1_workbench.{h,c}` (switch, screen, flying, notes, export), the Raven stores in
`ai_pilot.c` / `ai_pilot_pages.inc` (end of the file), `main.c` (mode `MODE_AC1WB`, the extras, AC TEST recording),
`garage.c` (hub entry), and the importer's `tools/acr_import/acr_ac1_ranking.{h,c}`.

## The switch (hidden)

The normal game carries it; nobody else sees anything. It is on only when **`ac1-workbench.txt`** holds the owner's
password and sits in one of these places (looked for in this order):
1. **next to the game** (beside `armored-corer.exe`; on Linux beside the `armored-corer` binary);
2. **in the save folder** (`acr_save_path()`: Windows portable `saves\`, Linux `~/.local/share/Hatdagger/Armored-CoreR/`);
3. **in the save folder's `ac1-workbench` folder**.

**Android** (2026-12-04): only 2 and 3 can be reached, so use DATA > SAVE LOCATION to pick a folder (the one Syncthing
shares) and put the file there. With the PC's `saves\` and the tablet's folder synced, both devices share the same
Ravens (`ac1-workbench/` is in the save folder): fly on either. Play on one device at a time and let Syncthing finish
before switching (`docs/SAVES.md`). The tablet needs its own AC1 disc import for the portraits and profiles. NOTES
typing on the on-screen keyboard is untried; the notes files sync too, so they can be written on the PC.

- Only the password's **SHA-256** is in the code (`k_pass_sha` in `ac1_workbench.c`): the repository is public, so
  the password itself is in no file, doc, commit or PR. Changing the password = a new hash in that table.
- The file's text is trimmed (spaces, line ends, a Notepad BOM); quotes around the password are allowed.
- A wrong or missing file is the same as no file: nothing is logged about why.
- Updates keep working (the file is not part of the game's zip, so an update leaves it alone).

With the switch off, hub ARENA > ARMORED CORE stays crossed out ("NOT PLAYABLE YET"), as before.

## The AC1 disc (optional, for the portraits and profiles)

Without it the workbench lists the 15 Ravens by name, AC and points (already in `docs/ARENA-AC1.md`). With it each
Raven also shows its portrait and profile text from the owner's disc.

- **Import:** drop the AC1 `.bin` / `.cue` on the WORKBENCH screen, or choose its row IMPORT THE AC1 DISC (the disc
  picker), or SYSTEM > RE-IMPORT, or `acr-import <AC1 disc> <import folder>`. Recognised by its boot file
  `SCUS_941.82` (USA). Nothing else is read from it and nothing else in the import changes (no restart).
- **What is read** (`acr_ac1_ranking.h`): `GG/COM/FDAT.T` entry 201 (module at RAM 0x8004ADA0), +0x73228: 16
  records of 16 bytes, rank 1 first: u32 pointer to the pilot's name, u32 pointer to the AC's name (both ended by
  `>`), u32 portrait 0-15, u32 points; the 16th is the player's own row (not written). Portraits: `MENU_TIM`
  entries 11-26 (8-bit TIMs, 120 x 128, one CLUT; portrait p = entry 11 + p). Profiles: `MENU_TIM` 27-41 (ranks
  1-15; ASCII, CR LF line breaks, ended by `>`).
- **Written:** `<import>/ac1/ranking.toml` (rank, pilot, ac, points, portrait = MENU_TIM entry, profile) and the
  two archives unpacked under `<import>/ac1/unpacked/GG/...` (AC1 shares every archive name with Master of Arena,
  so it never goes into the main `unpacked/`). Nothing from the disc is in the repository.

## The WORKBENCH (hub ARENA > ARMORED CORE)

One player, on this PC (refused in split screen, two hubs and online).

**The list:** the 15 Ravens (rank, pilot; on the right: portrait, AC, points, profile, fights recorded, the AC saved,
the pilot), then:
- **UNLIMITED EN** and **HUMAN PLUS** (on to start; A / LEFT / RIGHT switch; kept in `settings.txt`): player 1's AC
  in offline fights **nobody records**. Off while flying as a Raven, online, in the rankings, and in fights the
  save's own AI pilot learns from (an Arena fight or split screen versus with AI PILOT TRAINING on). Owner's choice
  (2026-12-04): no AI may learn that energy never runs out. Unlimited EN fills fighter 0's energy after every
  offline step (`main.c`, nothing in the fight rules changes); Human PLUS is level 9 for fighter 0
  (`SETUP_FIGHTER`).
- **EXPORT ALL** (below).
- **IMPORT THE AC1 DISC** (only while the disc isn't imported).

**A Raven's page:**
- **FLY AS THIS RAVEN / STOP FLYING AS THIS RAVEN.** Flying: **every part is unlocked**, the Raven's saved AC is put
  in the garage (or, before one is saved, **its listed build**, below, with the Raven's names), and **player 1's VS, Arena and AC
  TEST fights are recorded for that Raven** (not for their own AI pilot; same rules as AI pilot training: a win or
  a loss after 15 s; AC TEST counts only when its round is decided). The hub's top right says FLYING AS ...
  - **The save on disk keeps the player's own garage the whole time** (`hangar_save` writes the copy taken when
    flying began). STOP FLYING puts that garage back. Credits and parts won while flying are **not kept** (the
    unlocked parts could otherwise be sold). LOAD or NEW GAME while flying stops it (the loaded garage stays).
    Quitting while flying: the next start is the player's own garage, not flying.
- **LOAD THE LISTED BUILD** (only while flying as that Raven): the listed build again, over the garage's AC.
  The footer names the slots left to pick (PICK: FCS ...).
- **SAVE CURRENT AC AS THIS RAVEN:** the garage's AC now (parts, options, paint, emblem) becomes the Raven's, named
  after it (caps). Its pilot is fitted to it again (habits go to its weapons).
- **TEST FIGHT** (LEFT / RIGHT: the stage): the garage's AC against the Raven's AC flown by its pilot on the hard
  brain, as a Community Arena entry flies (the balanced pilot until a fight is recorded). The SPAR fight
  (`g_rogue_fight` 5): not recorded, booked nowhere. Back on the page with TEST FIGHT OVER: YOU WON / THE RAVEN
  WON / A DRAW.
- **NOTES:** free text (style, what it can do), up to 1200 characters. A starts typing (keyboard; Enter a new line;
  Esc or B saves). Also a plain file, `raven-NN-notes.txt`, that can be edited in Notepad (read again each time the
  WORKBENCH opens).
- **RESET RECORDINGS** (NO / YES): deletes the Raven's fights and pilot; its AC stays.

## The listed builds and emblems (owner, 2026-12-04)

From the project doc `claude/ac1-raven-builds.md` (the fan wiki; AC1 never fights these Ravens, so the parts were
read off its ranking pictures and are mostly guesses). `k_listed` in `ac1_workbench.c`, per Raven: the 11 slots by
part name (found in the import's names), `""` not known (the garage's part stays: pick it), `"-"` none; a two-slot
back unit in back L only; where the wiki gives a profile and a mission part, the profile's (Mizuho Kamui's core
XCA-00, Boss Savage's legs LN-3001). Then the game's fitting rules (`acr_gen1_build_load`). **Options stay the
garage's;** the owner picks the unknown parts (mostly the FCS: Losvaize, Barutazaru, Nick Kawasaki, Mizuho Kamui,
Peace Maker, White Queen, Boss Savage), checks and saves.

**Paint** (`k_listed_paint`, added 2026-12-04 on the owner's ask "do your best effort to match colors"): BASE,
OPTIONAL, DETAIL, JOINT on every part (CHANGE COLOR's 0..63). Ranks 1-3 are the owner's own picks (from his saved
Nine-Ball, Valkyrie, Fefnir); 4-15 were matched to AC1's ranking pictures (and Master of Arena's arena colours where
the same AC is there: Kitten, Crescent Ib, Hound, Fallen Fortune, Blockbuster) in his style: the lit colour as base,
a darker or second colour as optional, the accent as detail, joint 10, 10, 10. Ravens already saved keep their own
paint; LOAD THE LISTED BUILD puts the listed paint back.

Emblems: new emblem ids (`emblem.h`): **`c:N`** AC1's emblem sheets (MENU_TIM 8-10 of the AC1 import, the same 4 x 4
grids of 64 x 64 4-bit pictures as Master of Arena's samples; 32-45 the 14 ranked Ravens' emblems, ranks 1-14) and
**`p:N`** Project Phantasma's (Falcon: `p:0`, the Ravens' Nest "RN", the owner's pick; needs the Phantasma import).
A save holding one of these ids on a PC without that import just shows no emblem.

## The owner's ACs and the copies from Master of Arena (2026-12-04)

- **Ranks 1-12: the owner's own** (saved on his PC): their parts, options (`k_listed_options`) and paint are the
  listed builds, except the MoA twins below.
- **MoA first** (owner, later the same day: "start with MOA's versions as the base when possible"): for the six
  Ravens also in MoA's arena the listed build is MoA's, even where he had built one (his changes were only slight
  paint ones). His five (Fenrir, Crescent Moon, Pretty Kitty, Toufuku-go, Bounty) were replaced on his PC by the MoA
  copies, marked; his versions are kept beside them as `raven-NN-yours.toml`. **Not Nine-Ball:** MoA's Nine-Ball is
  wrong for this (the MoA disc's own Nine-Ball build is wrong; Armored-CoreR's arena loads it correctly, owner),
  so Hustler One keeps the owner's build. **Not Pretty Kitty either** (owner, 2026-12-04): MoA's Kitten is grey, AC1's
  is green camo, so she went back to the owner's AC1 build (his PC: `raven-06.toml` restored from `-yours`; the
  leftover `raven-06-source.txt` is ignored, as is any mark of a Raven no longer in `k_moa`).
- **Ravens also in MoA's arena** (`k_moa`, owner: "copy the data we have for the double listing units and mark them
  as copied from MoA"): Fenrir (Ex Arena Caterpillar 5, Hound), Crescent Moon (Humanoid 2, Crescent Ib), Pretty
  Kitty (Four Legs 4, Kitten), Toufuku-go (Humanoid 3, Fallen Fortune), Bounty (Humanoid 7, Invisible Q's), Blockbuster
  (Reverse Joint 1). Same parts as the wiki lists (checked; Fenrir's FCS is QX-9009 on the MoA disc, COMDEX-G0 on
  the wiki). Read at run time from this PC's MoA import (`arena/<folder>/<RR>.toml`: parts, options, colours; the
  names and the AC1 emblem stay the AC1 Raven's). Options the core has no room for are left off (MoA gives its
  arena ACs every option). Nine-Ball's MoA build is a different one: not used.
  - When the WORKBENCH opens, a MoA Raven with **no saved AC** gets the MoA AC saved
    for it and **marked**: `raven-NN-source.txt` says where from, the list shows **MOA** before its fight count, its
    page says AC: COPIED FROM MOA and the arena, and EXPORT ALL writes `ac_source = "moa:<folder>/<RR>"`. Saving an
    AC of his own over it takes the mark away. On the owner's PC (1-12 done) only Blockbuster is copied.
  - LOAD THE LISTED BUILD on a MoA Raven puts the MoA build in the garage.
- **MoA's AI for the MoA twins** (owner, 2026-12-04: "we can use the MOA AI and I will skip those items"): Fenrir,
  Crescent Moon, Toufuku-go, Bounty and Blockbuster are flown by their MoA opponent's own AI (the AI editor rows and
  the disc's AI record, exactly as its Ex Arena fight flies it: `moa_ai`, via `demo_rogue_roster`). Their page says
  PILOT: MOA'S AI (NO PILOTING NEEDED); TEST FIGHT flies that AI (log: "test fight against raven-NN ... (MoA's AI)");
  EXPORT ALL writes `ai_source = "moa:<folder>/<RR>"`, so the AC1 arena uses that AI for them. Fights recorded while
  flying as one of them are still kept, but nothing uses them. All five have Human PLUS 0 in MoA.
- Left to pilot: Hustler One, Losvaize, Barutazaru, Lynx Minx, Nick Kawasaki, Mizuho Kamui, Peace Maker, White Queen,
  Boss Savage, Falcon. Left to build by hand: Sledgehammer (13) and Vigilante (15).

## Nine-Ball's pulse rifle (owner, 2026-12-04)

Nine-Ball (Hustler One's AC) fires its **WG-XP2000** with **WG-HG512's stun (impact 4**; the XP2000 has 0) and **a
tick sooner (refire wait 6 -> 5**, the smallest step: about 15 % more shots). Only that AC, in two places: the AI's
Nine-Ball in the workbench's TEST FIGHT against Hustler One, and player 1 while flying as Hustler One (owner's
choice: his recorded fights as him have it too). Offline only. Not Master of Arena's Nine-Ball, and the part is
unchanged for everyone else. `wb_nine_ball` in `main.c` changes fighter k's own copy of the weapon in
`SETUP_FIGHTER`; the log says "Nine-Ball's WG-XP2000 (fighter k): impact 4, refire wait 5". When the AC1 arena is
built, its Nine-Ball takes the same (and the MoA Nine-Ball, if the owner wants it there too: not asked for).

**A Raven's pilot** is fitted after **every** recorded fight, from the first (not after 10 as a player's own AI
pilot: the analyzer only moves a number once it has enough data, so early fits stay close to balanced). It is always
fitted to the AC saved for that Raven: never BEST FIT, options as saved.

## Files (save folder, `acr_save_path()`; Windows portable: `saves\` next to the game)

`ac1-workbench/`:
- `raven-NN.toml` (NN = rank 01-15): the Raven's store, the same format as `ai-pilot/<save>.toml` (`[aipilot]`
  head, `[pilot]`, the AC as `ACRBUILD`, the newest 100 `[fight]` summaries).
- `raven-NN-notes.txt`, `settings.txt` (`unlimited_en`, `human_plus`).
- `AC1-RAVENS-EXPORT.txt`: written by EXPORT ALL.

## EXPORT ALL (`ACR-AC1-RAVENS 1`)

One text file to send in chat; to be committed later (e.g. as `data/ac1/ravens.txt`) and read by the real AC1 arena.

```
ACR-AC1-RAVENS 1
rules = 37            (ACR_REPLAY_RULES)
analyzer = 1          (ACR_GEN1_TRAIN_FORMAT)
[[raven]]             (15 of them, rank order)
rank = 1
pilot = "Hustler One"
ac = "Nine-Ball"
points = 150
fights = 12
pilot_fights = 12
has_ac = 1
notes = "..."         (\n for line breaks)
[pilot]               (when fitted: acr_gen1_pilot_write)
...
ACRBUILD 1            (when saved: acr_gen1_build_share_write, empty player)
[build] ...
[fight] ...           (every summary kept, so the pilot can be fitted again by a later analyzer)
[end-raven]
```

About 3.5 KB a fight: a full workbench (15 Ravens x 100 fights) is about 5 MB.

## Hustler One

Owner, 2026-12-04: Hustler One is in two lists, AC1's ranking and Master of Arena's Arena (his AC Nine-Ball). His AI
from the workbench will also replace that Nine-Ball's hard AI later; wins over the two count apart. Not done yet.

## Testing

- Headless (`claude/headless-testing.md` in the project; `tools/headless/shot.sh`): put the switch file beside
  `build/armored-corer`. Fresh save: `ok` (the NEW MAIL notice), then `left, down, ok` opens the WORKBENCH; `ok` a
  Raven; `ok` FLY AS; `down, ok` SAVE CURRENT AC. A recorded fight from there: `back, back, down, down, down, ok,
  ok, ok, ok, ok` (SUB ARENA) with `ACR_FAST_CARD=1 ACR_AIPILOT_TEST=1 ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=40000
  ACR_AIPILOT_MIN_MS=3000 ACR_HOLD="1,1,1,0,1"`; the log says "fight recorded for ac1wb:raven-01".
- Import: build an ISO of the AC1 pack's `SCUS_941.82`, `SYSTEM.CNF`, `GG/COM/FDAT.T`, `GG/MS/MENU_TIM.T` (e.g.
  with pycdlib) and run `acr-import` on it.

Checked 2026-12-04 (Linux, headless): import (15 Ravens, matches the disc), switch on / off / quoted with a BOM /
wrong, the screens, FLY AS + SAVE + an Arena fight recorded and fitted for the Raven (the save kept the player's
own garage), AC TEST recorded while flying, TEST FIGHT, EXPORT ALL, the extras on in AC TEST and off while flying.
Windows: a MinGW syntax check of the changed files. Not tried: a real Windows PC, typing NOTES on a real keyboard.

## Way back

Revert the PR (`docs/CHANGELOG.md`, "AC1 workbench"). The owner's `ac1-workbench/` folder is left alone by the
revert; the import's `ac1/` folder is unused then.

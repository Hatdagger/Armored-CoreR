# Gen 2: Armored Core 2's sounds and computer voice

What acr-import takes from the AC2 (USA, SLUS_200.14) disc for sound, where the game plays each sound, and how ACR
plays them for AC2 ACs (`ACR_GEN2` builds only). Added 2026-12-17.

## On the disc

AC2DATA.BIN's E block holds the sound banks. A split file's real data is its bytes from 0x8000 plus the first 0x8000
of the next file (the same shift as the stages).

| File | What |
|------|------|
| 2500 | Battle bank: 52 programs, program i plays sample (VAG) i |
| 2501 | Menu bank (codes 1001-1017), not imported yet |
| 2502 | Code table: u16 program + 1 per sound code. Codes under 1000 at index `code`; 1000+ at byte 0x4000 + 2 x code |
| 2600-2603 | Banks with a third chunk (sequences?), not looked at |
| 2900-2905 | Japanese computer voice, 6 banks of 16 lines |
| 2906-2911 | English computer voice, 6 banks of 16 lines |

Banks are Sony "IECS" HD/BD pairs (chunks SCEIVers, SCEIHead, SCEIVagi, SCEISmpl, SCEISset, SCEIProg). The 0x80-byte
container header holds the chunk offsets at +8 (HD at 0x80, then BD) and sizes at +0x28. Vagi entries are
{u32 offset in BD, u16 rate, u8 loop}. A program's split carries volume, pan, transpose and detune in its last 4
bytes; Smpl has the base note (+11), detune (+12) and volume (+16). acr-import bakes them into a pitch (sixteenths of
a semitone, played at note 60) and a gain: `(60 + prog transpose + split transpose - base note) x 16 + detune x 16 / 128`,
`gain = prog vol x split vol x sample vol / 127^3`.

Voice bank = 2900 + language x 6 + 2 x type + male (0x108200: the head part's word +0x8C, low nibble = computer type,
bit 4 = male). English even files are the female voices. The 16 lines:

| Line | Says |
|------|------|
| 0 | Main system engaging combat mode |
| 1 | Objective achieved, returning to normal mode |
| 2 | Defense damaged, aborting combat |
| 3 | Leaving combat area |
| 4 | Time limit exceeded |
| 5 | (unknown) |
| 6 | Primary target identified |
| 7 | Primary target destroyed |
| 8 | AC part acquired |
| 9 | AC temperature rising, danger |
| 10, 11 | System error (functions failing / lock-on system failing) |
| 12 | Mission failed |
| 13 | Main system engaging test mode |
| 14 | Enemy destruction verified, terminating test mode |
| 15 | Defense damaged, terminating test mode |

## Where the game plays them

Dispatcher 0x197EF8 (code / 1000: 0 = table 2502, 1 = its +0x4000 half, else the stage's own table); wrappers 0x198770
(a1 = note << 16 | volume, note 60 standard) and 0x1988F8 (positional, f12 = range in metres). A unit's sounds go
through 0x143498 (unit, code, volume, range) and the held loops through 0x1434B8. The volumes come from the parameter
table at 0x4298C8, which still has its debug names (jet vol 73, walk_vol 110, blade 84, land 99, dmgland 96,
oboo_open 93, oboo_charge 116, oboo_jet 120, oboo_fly 80, ex boost 100).

| Code | Sound | Where |
|------|-------|-------|
| 1 | Footstep | 0x1447E8 |
| 2 | Booster start (also overboost's jet, at 120) | 0x13A398 |
| 3 | Booster loop | held slot 1 |
| 4 / 5 | Hard landing / landing | |
| 7 | AC destroyed (note 65, 127, 1,800 m) | 0x1A29C0 |
| 9 | Missile flight loop | ballistics +0x50 |
| 10 | Blade | |
| 11 / 12 / 13 | Overboost open (press) / charged (30 frames) / flying loop | |
| 15 / 16 | Explosions (kind 7 records) | |
| 19 | Shield loop | held slot 3 |
| 22 / 23 | Energy out (charging) / AP under 10 %, every 30 frames | 0x1159B0 |
| 27 | Caution (heat over 0.8 of the limit, jamming, ...), every 60 frames | 0x115870 |
| 28 / 29 | Gun lock tick (every 10 frames) / locked | |
| 30 / 31 / 32 | Missile lock tick / new lock / last lock | |
| 36 | Dry fire | 0x147D30 |
| 38 / 39 | Idling | |
| 50 | Extension booster | |
| 3011 / 3012 | Water (stage table) | |

A shot's sound is in its ballistics record (file 10 at 0x180B0 + 0x100 x projectile, the projectile = the weapon row's
first word's high byte): +0x70 code, +0x74 volume, +0x78 range. The kind's init handler (0x1A1D90) plays it as the shot
spawns.

## What acr-import writes

`gen2/ac2/sfx/NN.wav` (one per program), `sfx/sounds.toml` (code, file, rate, loop start, pitch, gain per code),
`sfx/weapons.toml` (per AC2 weapon row: projectile, fire code, volume, range, and the flight loop for missiles), and
`gen2/ac2/voice/0-5/00-15.wav` (the English banks 2906-2911). acr_sfx_ac2.c.

## In the game (sfx.c, "Gen 2")

An AC2 AC (fighter `gen2`) plays AC2's sounds in place of Gen 1's: booster start and loop, overboost open, charge, jet
and flight, blade, landing and hard landing, footsteps, shield, destroyed, its weapons' own shot sounds and missile
loops, and for your own AC the AC2 FCS's lock beeps. With an AC2 AC of your own (GEN 2 PILOT) its computer speaks: the
start line (combat mode, or test mode in GEN 2 TEST), the end lines, and "AC temperature rising" on an overheat; the
voice follows the head part. Gen 1 ACs keep Gen 1's sounds. Range in AC2 metres is turned into ACR's drawn units
(1 m = 20.875); level G2_LEVEL is set by ear.

## Open

- The bullet hit sound was not found; hits play explosion 16 at 60 as a stand-in.
- Warning beeps settled 2026-12-17 (see "Warning beeps" below). Earlier trace kept for reference: Traced 2026-12-17:
  the HUD warning loop at **0x1159B0** walks bits 0-5 of the player unit's u16 **+0x10** (unit structs 0x38E0 apart
  from 0x2BB8F0) through the jump table at 0x433800. Each set bit shows HUD warning i through 0x117390(i, frames)
  (a per-player timer array at 0x1C7DBC8 + 2 i). Bit 0: 120 frames, no beep. **Bit 2: code 22** and bit 3: code
  23, each every 30 frames (battle clock gp-0x4E30 % 30 == 0), note 60, volume 0x50, only for the viewing player
  (unit +0x144 == gp-0x4D48), shown 2 frames at a time (so as long as the bit stays set). Bit 2 is set at
  0x141C38 after two count-downs from the AC's own words +0x81E then +0x820 (unit +0x12 bits 0x40, then 0x80
  while they run), started when (+0x744 & ...) and (+0xB8 & +0x74A) match: this is the LOOK UP + LOOK DOWN + OVER BOOST
  energy dump of build bit 21 (gen2-feel-pass.md), so beep 22 marks that charge's end, not a common warning. Bit 5 is set by 0x13E070 (an event handler's case 2). Code 22 is also played
  at 0x116D84 and 0x120660 (a once-per-0x321-mask change: the lock / radar HUD), code 21 at 0x117790 (every
  frame count where a timer crosses), code 27 at 0x115870 (every 60 frames).
- Positional codes 35 (0x1A3300, range 500, volume 127, after effect 0x16) and 20 (0x1A4534, volume 0x50) are
  played by projectile handlers next to kinds 9 and 16 (table 0x3EB5F0); neither kind is used by a player weapon
  row, so neither is the bullet hit sound.
- Footsteps every 0.4 s while walking, not on the walk clip's frames (approximate).
- Idling (38 / 39), the menu bank 2501, banks 2600-2603 and the Japanese voices are not used.

## Warning beeps (2026-12-17)

Two HUD loops beep for the viewing player only, at volume 0x50, note 60, on the battle clock's beat (gp-0x4E30):

- **0x1159B0** walks unit **+0x10** bits 0-5. Bit 2 (code **22**, every 30 frames) is the *charging* flag: set at
  0x139D74 when energy reaches 0 (energy word +0x08 zeroed) and at 0x141C38 by the energy dump; cleared at 0x139D3C
  when the bar is full again. So 22 is AC2's energy-out beep. Bit 3 (code **23**, every 30 frames) is set by the
  damage code at 0x140268 when AP (+0x04) x 10 < full AP (+0x800): the low-AP beep.
- **0x1157C0** walks unit **+0x12** bits 0-7 (jump table 0x4337E0). Bit 0 is a summary set at 0x138BE0 when any
  other +0x12 bit is set; it plays code **27** every 60 frames. The other bits show HUD cautions (0x1173B8, 120
  frames): 0x02 = +0xC92 count (0x139BDC, from 0x140A08), 0x04 = +0xCA2 count (0x13EB98), 0x08 = jammed (+0xC8C,
  the ECM frames, 0x1392A4), 0x10 = temperature over 0.8 (gp-0x7A78) of the limit and not yet overheated (0x13A070),
  0x20 at 0x139FD8.
- Overheat itself is +0x10 bit 15 (0x13A048), with no beep of its own.
- No missile-alert or "being locked" beep was found in either loop.

In ACR (sfx.c `g2_warn_beeps`): an AC2 AC you fly gets 22 while `gen2_charging`, 23 under a tenth of its AP, and 27
while its temperature is over 0.8 of the limit; Gen 1's AP-low, red-zone and drained beeps are not played for it.
The area-edge beep stays Gen 1's (AC2's not traced). Bullet hits still use the explosion stand-in.

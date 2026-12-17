# Gen 2: Armored Core 2's arena screens

How AC2 (USA, SLUS_200.14) draws its arena menu, read from the game code with `llvm-objdump -d --mcpu=mips3`
(file offset = address - 0xFF000), and how ACR draws the AC2 ARENA from it (src/platform/sdl3/arena_ac2_screens.inc,
ACR_GEN2 builds). Found 2026-12-17. The ladder's rules are in gen2-arena.md "The ladder".

## How AC2 builds a menu

AC2's menus are not pictures: they are boxes and windows the code places by number on a 640 x 448 screen, with the
game's own font. Two calls do nearly all of it:

| Call | What | Arguments |
|---|---|---|
| 0x24C8A0 | a plain box | f12-f15 rect (x, y, w, h); a1-a3 its colour; t0-t2 the colour when focused; f16 a speed; t3 the frames to wait before it opens |
| 0x24EBA8 | a titled window | a1 style 0-5; a2 the title (copied to +0x46); a3 the body text (+0x90); f12-f15 the rect; f17-f19 + stack the rect it opens out from; f16 a spacing |

Both open from their centre: 0x24C928 grows the box by half its size / 6 a frame (6 frames). The window styles
(jump table 0x436DC0, colours stored at +0x70 and +0x80):

| Style | Rim / title | Body | Used for |
|---|---|---|---|
| 0 | 5, 125, 150 | 2, 99, 119 | AC NAME, PILOT NAME |
| 1, 3, 5 | 23, 66, 109 | 17, 52, 85 | MESSAGE windows ("Challenge opponent?", "Credits acquired.") |
| 2 | 5, 125, 150 | 2, 77, 99 | BATTLEFIELD |
| 4 | 159, 68, 10 | 128, 54, 8 | a MESSAGE (a warning, 0x256FEC) |

Text (0x253420): 24 lines apart (`@/`), a space moves 12 across, other letters 6, 10 or 12 by width, Shift-JIS
pairs 24; `@c1` switches to the second colour. Colours at 0x4271E0: (128, 128, 128) and (128, 48, 48), PS2 values
where 128 is full: white and red. Line breaks and CR/LF in the text are skipped; spaces are not.

## The screens

**Ranking board** (0x253F8C, built from the arena block 0x3B8C80): one row a rank, ranks 1 to 50 (80 with the
block's +0x16 set). Row k: a box at x 56 (88 x 32) for the rank, colour (5, 125, 150), and a box at x 152 (420 x 32)
for the pilot, colour (2, 99, 119); both turn (255, 134, 45) orange when focused. Rows are 40.5 apart, the first at
y 46 (less the scroll), each opening 5 frames after the one above. The row status is set as in gen2-arena.md:
1 normal, 2 the one you can challenge, 3 beaten.

**A Raven's profile** (0x255AE8, 0x2567C4 each frame): a box (16, 56, 88 x 32) beside the AC NAME window
(style 0, 112, 56, 304 x 52), the PILOT NAME window (style 0, 16, 116, 304 x 52) and the pilot's words in a box
(16, 176, 392 x 216), printed from (box + 16, box + 12) (0x2575C8). The record's text (Raven file + 0x8160, see
gen2-arena.md) is laid out with spaces: 8 lines a page, the first six start 12 spaces (144 px) in, which leaves a
144 x 144 place for the emblem; a line break with no `@/` ends a page's last line. Six more items go up at
(336 + 20k, 72 + 16k, 120 + 12k x 220) labelled AP, OFFENSE, DEFENSE, MOBILITY, AMMO, PILOT RANK (table 0x427BA0,
the first five given 10, PILOT RANK a value of its own); what they show and when was not traced. A picture is
picked by your rank (0x25621C: ranks 1, 2, 5, 10, 20, 30, 40 -> pictures 0-7, from (gp-0x44F8) + 0x27E80 + n x 0x200).

**The challenge** (0x2562B4): a MESSAGE window (style 1, 168, 158, 304 x 72, opening from 160, 150, 320 x 120)
asks "Challenge opponent?", and the BATTLEFIELD window (style 2, 172, 96, 296 x 236, from 136, 84, 368 x 260) lists
the arenas. The names (table 0x427B00, 21 entries) include ABANDONED_HIGHWAY, SLUICE_GATE, ETAL_BASE,
BATTLE_DOME, EMERAUDE_CARIER, ORBITAL_RING, FALNA_CRATERS, ZIO_MATRIX'S_MARS_HG, ARDEN_RIVER, LAVA_ZONE,
MALEA_BASE, OLD_DOME_OF_MURAKUMO, ABYSS and CAVE; the pick becomes a map number from 70-89 (table 0x427B50,
indexed by block + 0x7581, 0x2570F0). Which name is which of the stage files 150-157 is not settled, so ACR still
says AC2 ARENA 1-8.

**After the fight** (0x2544A4, pay 0x253BD8): "Credits acquired." (the prize x 100, with the amount formatted by
0x259650 and "%s%s") and "Special part acquired." in a MESSAGE window (style 5, 156, 96, 328 x 244, from 144, 84,
352 x 268). Other strings of the menu: PILOT RANK, ARENA REPORT, CHALLENGE, WIN.

## In ACR

`arena_ac2_screens.inc`, used for `ACR_GEN1_ARENA_AC2` in ACR_GEN2 builds; the other ladders keep ACR's screens.
The 640 x 448 screen is scaled into the top 436 HUD lines, ACR's button hints under it. The boxes and windows open
from their centre over 6 frames, the board's rows 5 frames apart.

| Screen | As AC2 | ACR's own |
|---|---|---|
| Board | the two boxes a row, their colours, 40.5 apart from y 46, orange focus | the list scrolls with the cursor (10 rows); the pilot you can challenge in red with CHALLENGE, beaten ones grey, YOU on your row |
| Profile | rank box, AC NAME, PILOT NAME, the words box with its pages and the emblem beside the first six lines | the AC on the right (AC2 shows it in its menu scene); pages turn every 8 s; the six AP ... PILOT RANK items are left out until traced |
| Challenge | BATTLEFIELD (style 2) and MESSAGE "Challenge opponent?" (style 1) | both at once: the stage preview in BATTLEFIELD, the MESSAGE moved under it; LEFT/RIGHT picks the arena |
| Result | "Credits acquired.", "Special part acquired.", MESSAGE style 5 at AC2's rect, titled ARENA REPORT | WIN / LOSE, the opponent, PILOT RANK old > new, END / RETRY / NEXT |

The VS screen before a fight is ACR's (vs_screen.c); no pre-fight Raven intro was found in AC2's arena code.

acr-import keeps the words' leading spaces and turns a bare line break into one (acr_arena_ac2.c), so the profile
needs RE-IMPORT DISC for AC2 to lay the words out beside the emblem; an older import shows them without it.

## Open

- The six items AP, OFFENSE, DEFENSE, MOBILITY, AMMO, PILOT RANK on the profile: what they draw (0x250AD8 /
  0x251048) and from what.
- The rank pictures (0x252C60) and the window frames' own drawing (0x24ED78 through 0x198770).
- Which arena name and map number is which stage file; AC2's font (usa/menu_texture.cmb) is not imported, ACR's
  8 x 8 font stands in at AC2's 12 px.

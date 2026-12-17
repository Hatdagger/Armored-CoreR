# The Calder City story

A light campaign (2026-12-17): our own missions flown in order, each with its own story briefing, a mail after it,
and an ending. It is ACR's own story, set in Calder City (the city of the ACR ARENA leagues,
[ACR-ARENA.md](ACR-ARENA.md)), with no characters from the series. There are no factions and no part unlocks: the
story pays a bonus once at each arc's ending.

It has two arcs in one list: **arc 1, Calder City** (chapters 1-10, 100,000 C) and **arc 2, The Winter Line**
(chapters 11-20, 150,000 C, added the same day), which uses the newer missions: our own maps 177-180 (C55-C61) and
the boss ACs (C52, C63, C65, C66). Chapter 11 opens as soon as chapter 10 is won.

The older [STORY.md](STORY.md) is a different, much bigger design (affinities, Wednesday, Nine-Ball) that was never
built; this campaign doesn't follow it.

## Playing it

- **MISSIONS > CALDER CITY STORY** (the last folder) lists the chapters reached: the cleared ones (fly them again;
  nothing moves) and the open one (`NEW`). Later chapters show as `???`.
- A chapter's briefing is its mission's briefing with the story's pages in front, and the chapter as its title.
  The mission itself is flown exactly as from the ARMORED CORE [R] folder (same pay and report).
- Winning the open chapter from this folder clears it. Flying the same mission from another folder doesn't.
- After each chapter a mail arrives in **MAIL > ARMORED CORE [R]** (NEW MAIL). The prologue mail is there from the
  first start and points to the folder.
- After the report of an arc's last chapter (10 and 20): that arc's ending pages (A after a moment), then its bonus
  and an epilogue mail. With arc 1's ending a second mail, "Winter work", opens arc 2.
- An ending that was due but not seen (the game closed on the report) shows on the first press in the folder.
- The list scrolls (14 rows; MORE BELOW / MORE ABOVE). The line under it names the arc the cursor is in and how
  many of its chapters are cleared.
- A chapter whose mission can't be flown with your import shows `NEEDS DISC`; X skips it.

## The chapters

| # | Title | Mission | Story |
|---|---|---|---|
| 1 | First Light | C3 Crater Patrol | First job for Chrome: clear the gunships over the meteor basin. |
| 2 | Both Sides | C1 Warehouse Raid | Murakumo pays you to hurt Chrome back. A salvage firm with no office booked out the store's racks. |
| 3 | The Causeway | C7 Causeway Blockade | The island's "salvage crates" were empty: someone got there first. |
| 4 | Iron Giant | C26 Tank Breaker | Stop Chrome's giant tank. The city watches; your name goes round. |
| 5 | Salvage Rights | C2 Salvage Squad | TAURUA's squad strips the wreck, paid from a Chrome account Chrome closed a year ago. |
| 6 | Deep Water | C5 Seabed Sweep | The lab's attacker had no Chrome registry and armour cut from the tank. |
| 7 | Air Base | C28 Hangar Hall | The bays were stripped of enough parts for six ACs. The firm has a name: ASHGATE. |
| 8 | Old Friends | C34 Squad Rematch | TAURUA talks: ASHGATE paid them, and runs its fake contracts from the grey plain fort. |
| 9 | The Grey Fort | C4 Fortress Breach | The fort's relay logs give ASHGATE's desert camp. Three Ravens join you. |
| 10 | ASHGATE | C35 Raider Waves | With KESTREL, WREN and TERN, break ASHGATE's six stolen ACs. Ending. |

All ten are on Master of Arena maps (C28 on our own map 171, built from MoA's map 14), so a Master of Arena import
is enough.

### Arc 2: The Winter Line

With ASHGATE's band broken, the corps' war moves to the freight line north of the city and both hire aces by name.
The parts those aces fly all come from one broker, ASHEN: ASHGATE's founder, three times reported destroyed.

| # | Title | Mission | Story |
|---|---|---|---|
| 11 | The Winter Line | C55 Depot Sweep | Take the Rail Depot back for Murakumo. Crates there carry ASHGATE's mark in fresh paint; one wreck at its camp was an empty shell. |
| 12 | Last Train Out | C56 Last Train Out | Hold the yard for Chrome's trucks. Their "scrap" is tank armour for a Chrome project called LAZARUS. |
| 13 | Coastal Guns | C57 Silence the Battery | Open the sea lane. Both corps start hiring aces: GLINT, SOLSTICE, MARSHAL. |
| 14 | Long Shot | C63 Long Shot (boss) | Beat the sniper GLINT. Its rifle came from a broker called ASHEN, who delivers from the Battery Isles. |
| 15 | Isle Hunters | C58 Isle Hunters | Clear the squad guarding ASHEN's drop point. ASHEN founded ASHGATE; Chrome hired him instead of arresting him. |
| 16 | Hailstorm | C52 Hailstorm (boss) | Beat SOLSTICE. Every part ASHEN sells has his own tracker in it. |
| 17 | Twin Command | C59 Decapitation | Unmarked trucks strip the field after each fight: ASHEN is farming the war for parts. |
| 18 | Frost Line | C61 Frost Line Clash | Five ACs on his parts in one place. The Nest gets to the wrecks first; the trackers point under the city. |
| 19 | The Warden | C65 Warden's Call (boss) | Beat MARSHAL, who didn't know what he was guarding. He names the sealed hall. |
| 20 | Revenant | C66 Revenant (boss) | ASHEN in Lazarus, built from the giant tank's armour. Ending. |

Chapters 14, 16, 19 and 20 are on Master of Arena maps. Chapters 11-13 and 15 are on our maps 177 / 178 (built from
Armored Core's maps, so they need an Armored Core import) and 17 and 18 on 179 / 180 (Project Phantasma). Without
that disc a chapter shows `NEEDS DISC` and X skips it; the story's mail still arrives for the chapters flown.
Not used: C53, C54, C64 (bosses), C60, C62.

## Changing it

- Text, order and mail: `src/gen1/acr_gen1_story.c`. A chapter is `{ title, mission id, alt id or NULL, sender,
  { up to 3 pages }, { mail from, subject, body } }`. `alt` is flown when the mission is missing or can't be flown.
  Pages: lines of at most 36 characters, at most 7 lines, `@1`..`@0` highlights (test_gen1_story checks this).
- Adding a chapter at the end is safe for saves (they keep a count of chapters cleared). Inserting or removing one
  in the middle shifts what a save's count means, and the mail read bits (bit 1 + chapter).
- Arcs: `acr_gen1_story_arcs` (same file): name, first chapter, count, opener mail, epilogue mail, ending pages,
  bonus, read bits. A third arc is a new row, its chapters appended, and `ACR_GEN1_STORY_ARCS` raised. Mail read
  bits left: 21-28 (so 28 chapters at most before `read` has to grow).
- `story_done` in the save counts the arcs whose ending was seen (0, 1, 2). A save from before arc 2 has 0 or 1,
  which means the same thing: it carries on at chapter 11.
- Screens: `src/platform/sdl3/missions_story.inc` (included by missions.c). Save lines:
  `acr_gen1_mission_record_write` / `_read` (`story_cleared`, `story_done`, `story_read`).

## Testing headless

- Story folder: from the hub, `right, ok` (MISSION SELECT), `up, ok` (the last folder). Set `ACR_NO_TIPS=1`.
- A chapter won: `ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=5000`, then the briefing's pages with `ok` and `ok` on the
  question. The log says `missions: story chapter N cleared`.
- The ending: set `story_cleared = 9` in the save's `[missions]` section and win chapter 10 (arc 2's: `story_cleared
  = 19`, `story_done = 1`, win chapter 20). `current-save.txt` holds an absolute path: point it at the copied home
  when copying a test home.
- Arc 2 needs the three-disc import (stages 177-180 present). Checked headless at 640x480 on 2026-12-17: the list
  at chapters 11 and 20 (scrolled), briefings, each of chapters 11-20 won (`story chapter N cleared`), arc 2's
  ending and its 150,000 C, arc 1's ending again, and the mail folder.
- Not checked yet: owner play-through on a real screen, split screen (each player's story is their own record).

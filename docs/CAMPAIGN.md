# The Calder City story

A light campaign (2026-12-17): ten of our own missions flown in order, each with its own story briefing, a mail
after it, and an ending. It is ACR's own story, set in Calder City (the city of the ACR ARENA leagues,
[ACR-ARENA.md](ACR-ARENA.md)), with no characters from the series. There are no factions and no part unlocks: the
story pays a 100,000 C bonus once, at the ending.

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
- After the last chapter's report: the ending's pages (A after a moment), then the bonus and an epilogue mail.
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

## Changing it

- Text, order and mail: `src/gen1/acr_gen1_story.c`. A chapter is `{ title, mission id, alt id or NULL, sender,
  { up to 3 pages }, { mail from, subject, body } }`. `alt` is flown when the mission is missing or can't be flown.
  Pages: lines of at most 36 characters, at most 7 lines, `@1`..`@0` highlights (test_gen1_story checks this).
- Adding a chapter at the end is safe for saves (they keep a count of chapters cleared). Inserting or removing one
  in the middle shifts what a save's count means, and the mail read bits (bit 1 + chapter).
- Screens: `src/platform/sdl3/missions_story.inc` (included by missions.c). Save lines:
  `acr_gen1_mission_record_write` / `_read` (`story_cleared`, `story_done`, `story_read`).

## Testing headless

- Story folder: from the hub, `right, ok` (MISSION SELECT), `up, ok` (the last folder). Set `ACR_NO_TIPS=1`.
- A chapter won: `ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=5000`, then the briefing's pages with `ok` and `ok` on the
  question. The log says `missions: story chapter N cleared`.
- The ending: set `story_cleared = 9` in the save's `[missions]` section and win chapter 10. `current-save.txt`
  holds an absolute path: point it at the copied home when copying a test home.
- Not checked yet: owner play-through on a real screen, split screen (each player's story is their own record).

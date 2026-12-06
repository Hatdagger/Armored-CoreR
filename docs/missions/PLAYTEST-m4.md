# Play-test: Recover Meteorite (Master of Arena mission 4)

Played from its spec since chat 4u (2026-12-06), with the hover craft (new) and the enemy-AC player (Regulon).
Compare with the real game where you can. Each line: what to do, what should happen, what would be wrong. Times
are in seconds (22 game ticks to a second).

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-04`
(straight into the mission).

This mission was flown in the sandbox on the real map (the units destroyed by test switches; no pictures are
kept). What is marked *seen* happened there.

## The mission in one line
A meteorite has come down. Five hover craft guard the site; destroy them, then Regulon (an AC from the Sub-Arena)
arrives. Destroy him too.

## Checklist
1. **Start.** In the game a film shows the meteorite falling. Here it is skipped: its two lines come one after the
   other, then a short freeze and "Combat system engaged". *Seen.*
2. **About 5 seconds in**, Lana says unknown units are coming and to destroy them all. *Seen.*
3. **The ground near the crater stays solid.** Shoot the ground and the buildings around the impact site: nothing
   should vanish. *Seen in the code test.* Wrong: a big piece of ground or a building disappearing when hit (that
   was the old behaviour).
4. **Small props** (crates and the like) near the site break with one hit and disappear, as in the game.
5. **The hover craft** (five, AP 1,600 each): they float low over the ground (about 200 up, following its shape),
   come at you fast, fire long bursts of 20 shots when you are within about 4,000, and every so often one heavy
   shell when you are ahead of them. They don't fly high. *Seen (height, approach, firing).*
6. **All five destroyed:** about 1 second later Lana's line (he won, as expected); when it is over, Regulon arrives
   and his film's line plays (it is Regulon, of the Sub-Arena); about 1 second after him, a warning about his rapid
   fire. *Seen.*
7. **Regulon destroyed:** less than half a second later "well done, return to base"; once that line is gone and
   the radio stays quiet a moment, "Battle over" and the mission is complete. *Seen.*
8. **Out of area:** leaving the combat area ends the mission (the engine's rule, as other maps with area boxes).
9. **No other way to lose** than being destroyed: no time limit.

## Tell me how these compare with the real game
- The crater: in the game the eight pieces near the impact are swapped for wrecked versions at the start. Here they
  keep their whole look (but stay solid). Does the ground there look different in the game?
- The meteorite itself isn't shown (it only appears in the intro film).
- Where Regulon appears: here at his own spot; in the game his film may move him somewhere else.
- The hover craft's heavy shell looks like an ordinary shot here.

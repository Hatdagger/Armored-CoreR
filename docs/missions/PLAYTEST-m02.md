# Play-test: Destroy Berserk MTs (Master of Arena mission 2)

Played from its spec since chat 4b (2026-11-30). Compare with the real game where you can. Each line: what to do,
what should happen, what would be wrong. Since chat 4e the hidden part is drawn on the ground as the part itself
(your decision, 2026-12-02); `ACR_SHOW_POINTS=1` still adds a green glow to every usable point.

Your import refreshes itself once on the first start with this build (it reads the maps again). If the log says
`no map sections in the import`, re-import your disc.

## The mission in one line
Break the production line (the "Maintenance Computer"), then destroy every MT. Two locked gates are on the way;
each has a lock you have to destroy first.

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | Start the mission | "Combat system engaged." About 1.5 seconds before you can move | you can move at once |
| 2 | Watch the first MTs (small flying drones) | They come at you from wherever they are, flying straight in the direction they face, never side-stepping. They fire long bursts: 10 shots | they sit still until you are close; bursts of 5 |
| 3 | Step out of an MT's view in the middle of a burst, then back | The burst stops and carries on when it can see you again | it keeps firing at where you were |
| 4 | Let an MT fly into a wall | It stops there; about half the time it turns straight back toward you | it slides through, or blows up |
| 5 | Go down to the factory floor and walk up to the first gate | Radio: "Cannot unlock gate." then Lana: "Find the locking mechanism that controls the gate. You must destroy it first." (once only) | the gate opens; no line |
| 6 | Find the gate's lock and destroy it (2,000 HP). By the map's numbers it is in the area before the gate, on the right side as you face into the factory; the second gate's lock is in the same area on the left | Radio: "Gate lock unlocked." The gate stays shut | the gate slides open by itself; no line |
| 7 | Stand at the gate and press the **blade button** | The gate opens. Your blade does not swing | nothing happens; the blade swings instead |
| 8 | Same thing with **no blade fitted** (try once) | The gate still opens | it doesn't |
| 9 | Hidden part: on the factory floor past the first gate, far over on the left side (by the map's numbers; if left and right turn out swapped, tell me). Stand in front of it, press the blade button | Radio: "AC Head part acquired." HD-HELM is in your garage right away. The log says `part found` | nothing; or you only get it after winning |
| 10 | After 9, quit or lose the mission, look in the garage | You still have HD-HELM | it is gone (tell me: that part of the rule is a guess, see below) |
| 11 | Start the mission again owning HD-HELM | The part is not there. The log says `the hidden part at point 4 isn't here (you own it)` | you can pick up a second one |
| 12 | Near the far end, destroy the four MTs that hang around the production line, without breaking the line | Each one comes back at its spot after a moment, with full AP, for as long as you stay near | they stay dead |
| 13 | Destroy every MT you can find but leave the production line | The mission does not end | "Battle over" |
| 14 | Walk up to the second gate (in front of the production line) | Lana: "Find the locking mechanism for the gate." (once) | the first hint again |
| 15 | Destroy that gate's lock (line 6), use the gate, destroy the production line behind it (3,000 HP) | About 2 seconds later, Lana: "The production line has been stopped. Destroy all remaining battle units." | no line; the line at once |
| 16 | Destroy the last MTs | They stay dead now. About 1.3 seconds after the last one: "Battle over. Combat system disengaged." Then the mission ends complete | it ends at once; it never ends |
| 17 | Let them destroy you (another run) | Mission failed the usual way | |

## New in chat 4e (2026-12-02)

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 18 | Look at the hidden part's spot (line 9) | The head part itself lies there, slowly turning, a bit larger than on an AC. It **sits on the floor** | it floats above the floor or is sunk into it (tell me which, and roughly how far) |
| 19 | Pick it up (line 9) | The part disappears from the ground | it stays |
| 20 | **Out of area.** On the start level (not the factory floor), go to the far end of the map: by the map's numbers the combat area ends about 12,000 units from the start along the map's length, the outer box at about 14,600 | "Out of area. Combat halted." and the mission ends as **failed** | nothing; it ends somewhere else |
| 21 | Go down to the **factory floor** and walk as far as you can in every direction | It **never** ends for being out of area there (the floor is below the outer box, so it doesn't count; read on the disc) | it ends |
| 22 | **Smoke.** Fit the back weapon WR-RS7 (SPECIAL ROCKET) and hit an MT | The MT gives off smoke puffs for about 9 seconds (one a step, as many steps as the hit's attack: 200) | no smoke |
| 23 | **Burn.** Fit the hand weapon WG-FGI-00 (FLAME SHELL) and hit an MT that survives the hit | It burns for about 4.5 seconds (100 steps), losing a sixteenth of the hit's damage every step (about 6 times the hit in all), whatever its defence | no burn; it burns forever |
| 24 | While an MT burns (line 23), watch how it moves | Tell me what it does. Guess: it may shuffle on the spot, because every burn step counts as a hit and a hit turns its walk around (that turn-around is itself a guess, see RUNNER.md). On the real game, does a burning MT keep walking? | - |

## New in chat 4f (2026-12-02): the radio's timing

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 25 | Start the mission and watch the messages | "Combat system engaged." stays about 3 seconds; any line said meanwhile comes **after** it, never on top of it | a line replaces another mid-way |
| 26 | Use the first locked gate (line 5) | "Cannot unlock gate." stays about 3 seconds, then Lana's hint, which stays about as long as her voice clip on the real game | the hint cuts the first line short |
| 27 | Destroy the last MTs while Lana is still talking | "Battle over" cuts her line off at once | it waits for her |

## What is not there yet (known, not bugs)
- **Eight small solid props** near the start (things that pop when bumped) are not drawn and not solid.
- **Sounds and music** of the mission (the engine's numbers aren't matched to your import's sounds yet).
- The MTs can't fly off the edge of a floor.
- One guess: that you keep a found part after a failed mission is read from the mission code; whether the hub
  takes it back afterwards could not be checked without playing (line 10 checks it on the real game too, if you can).

## While you are at it: Eliminate Fugitive (mission 0) changed too
- Its drones now come from farther away and fire a little more often between bursts.
- Destroying the gate's control device now gives "Gate lock unlocked." and the gates **stay shut until you use
  them** (blade button at the gate). Before, they slid open on their own. Check that this matches the real game.

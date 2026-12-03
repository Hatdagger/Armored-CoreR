# Play-test: Attack Chrome HQ (Master of Arena mission 14)

Played from its spec since chat 4q (2026-12-03), with the enemy-AC player (two-legged ACs since chat 4o).
Compare with the real game where you can. Each line: what to do, what should happen, what would be wrong. Times
are in seconds (22 game ticks to a second).

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-14`
(straight into the mission).

This mission was flown in the sandbox on the real map, with the clock cut short (no pictures are kept). What is
marked *seen* happened there.

## The mission in one line
One enemy AC, **Hercules** (two legs), comes at you in front of the Chrome HQ. Destroy him within 3 minutes.

## Checklist
1. **Start.** No "Combat system engaged" line and no frozen start: you can move at once (the disc's mission 14
   never calls the start routine). *Seen.* Wrong: a short freeze, or line 151.
2. **Radio.** Bugzy ("he's coming right at us", from the skipped intro film), then Lana: the time limit, then the
   enemy's missiles. *Seen.*
3. **Destroy Hercules** in time: "Mission complete" and Hercules marked beaten (rank 21). Tested in the unit tests;
   not yet flown.
4. **Let the clock run out.** The film is skipped: Hercules is shut inside the HQ at once and stands still; the gate
   stays shut; Lana says "Time is up. Retreat!". *Seen.* Wrong: the "out of time" ending at once, or Hercules still
   outside.
5. **The HQ fires.** Right away, then about every 1.2 seconds (26 ticks), four streaks come down at you from the
   four corners of the sky. *Seen* (each volley hit). Wrong: none, or one at a time.
6. **The end.** When Lana's line is over: "Mission failed. Combat system disengaged." *Seen.*

## Tell me how these compare with the real game
- The streaks are drawn as plain enemy shots here (the real ones look like the AW-XC65's energy shot), they fly
  dead straight (the game's may wobble a little), and they aim at the middle of your AC.
- They count as Hercules's shots here: in the game they could also hit anything in their way.
- How much a volley hurts you (here about 140 AP a streak), and whether one can destroy you before the end.

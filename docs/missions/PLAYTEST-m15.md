# Play-test: Destroy Giant Tank (Master of Arena mission 15)

Played from its spec since chat 4b. Compare with the real game where you can. Each line: what to do, what should
happen, what would be wrong. Times: 22 game steps = 1 second.

## The mission in one line
Destroy the giant tank's seven guns: four main cannons, one missile pod, two smaller cannons.

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | Start the mission | "Combat system engaged." About 1.5 seconds before you can move | you can move at once |
| 2 | Wait for the music | The mission's music (number 39 in the log: `mission spec: music 39`) starts once that line is gone, 65 steps (3 seconds) in | it starts at once, or never |
| 3 | Get within 15,000 of a main cannon | It turns to you and fires one heavy shot, then waits about 1.4 seconds (30 steps) | it fires bursts |
| 4 | Stay in front of the missile pod (any distance up to 25,000) | 4 missiles, a third of a second apart, then about 9 seconds of quiet (200 steps). It fires even without a clear line to you | it waits for a clear view |
| 5 | Destroy a main cannon | Its wreck keeps smoking (a grey puff about every third of a second) while you are within 12,000 | no smoke; smoke after you leave |
| 6 | Destroy all seven guns | At once: "Battle over. Combat system disengaged." About 4.5 seconds later, complete | anything else needed |

## Out of area (new in chat 4e)

The map has three area boxes (event points 0-2, class 249, read from your disc's map). Leaving the combat area
means: still inside the big outer box, but outside both inner ones.

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 7 | Drive away from the middle of the map, out past about 14,500 units (by the map's numbers the inner boxes end at about 11,500-15,000 from the middle, the outer one at about 23,000-28,000) | "Out of area. Combat halted." and the mission ends as **failed** | nothing happens; it ends well inside the battle |
| 8 | Same, but keep inside the inner area along its edge | Nothing | it ends |

## Where this comes from
The spec `moa-m15.json` (ACG1PLUS); out of area: engine `0x8005273C` (player block +0x08 bits & 7 == 1), the
boxes' handler m2 `0x800A3408` (ACR docs/missions/RUNNER.md). Ten missions have three boxes each (1-8, 13,
15). **Corrected in chat 4g:** mission 8's outer box is not empty (its corners are 16-bit sums that wrap round;
the earlier note read them without the wrap), so **mission 8 can end by out of area** too. Mission 8 is an
outline (it plays only with `ACR_MISSION_SPECS=all`).

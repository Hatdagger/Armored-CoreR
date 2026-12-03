# Play-test: Assist MTs (Master of Arena mission 12)

Played from its spec since chat 4c (2026-12-01). Compare with the real game where you can. Each line: what to do,
what should happen, what would be wrong. Since chat 4e the hidden part is drawn on the ground as the part itself
(your decision, 2026-12-02); `ACR_SHOW_POINTS=1` still adds a green glow to every usable point.

## The mission in one line
Destroy the six enemy MTs before they destroy your three allied MTs.

## One thing ACR does differently from the disc (your decision, 2026-12-01)
On the disc the allied MTs pick the nearest machine of **any** side (you and each other included) and MoA's shots
hurt anyone they touch. ACR keeps sides: allies only go for enemies, and nobody's shots hurt their own side. If you
play the real game, line 13 below says what to look for there (live test 112).

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | Start the mission | "Combat system engaged." About 1.5 seconds before you can move | you can move at once |
| 2 | Wait right after you can move | About **1 second** later (20 game steps): a message that three allied units are still alive and to rescue as many as you can | no line; it comes at once or much later |
| 3 | Look for the allies | Three MTs on your side: two of them near each other, about 7,000 units from the start, the third far off on its own on the other side of the start | they shoot at you; they stand still forever |
| 4 | Watch an ally and an enemy meet | They walk toward each other and trade short bursts (3 shots). The allies' shots are weak (attack 50, energy); the enemies' are much stronger (attack 200, energy) | allies kill enemies quickly |
| 5 | Stay out of the fight for a while (about 20 seconds) | The enemies wear the allies down. In the sandbox, with you standing still, two allies were lost after about 18-20 seconds and the third after about 75 | allies never take damage |
| 6 | Let one ally be destroyed | A short scream over the radio, **once** for that ally (each ally has its own) | no line; the line repeats |
| 7 | Watch the six enemies when you and the allies are both near | They **spread out**: not all six go for the same machine; one already chosen by others counts as farther away (the disc's target sharing) | all six pile onto one target |
| 8 | Destroy all six enemies with at least one ally alive | At once: "Battle over. Combat system disengaged." About 4.5 seconds later the mission ends as **complete** | needs anything else; ends as failed |
| 9 | Play again and let all three allies be destroyed | About **1 second** after the last one: "My squad has been destroyed. The mission has failed." When that message is gone: "Mission failed." and about 4.5 seconds later the mission ends as **failed** | ends at once; no message |
| 10 | Same as 9, but destroy the last enemies in that second | Still failed: once the last ally is down, the win can't happen any more | it ends as complete |
| 11 | Hidden part (P/CV, an FCS): far from the start, about 29,000 units away by the map's numbers, past where the enemies start and on lower ground. Stand in front of it, press the **blade button** | "AC FCS acquired." It's in your garage at once. The log says `part found` | nothing happens |
| 12 | Start the mission again owning that FCS | The part is not there | you can pick up a second one |
| 12b | Before picking it up (line 11), look at its spot | The FCS itself lies there, slowly turning, a bit larger than on an AC, **sitting on the floor** (the spot is on lower ground) | it floats or is sunk into the slope |
| 13 | **Real game only** (not ACR): stand next to an allied MT with no enemy near | On the disc it may turn its gun on you or on another ally and fire, and the hits cost AP. Tell me what you see (live test 112) | - |

## Where this comes from
Every line is from the disc (module 12's every-step routine `0x800A4640`, the allied MT's routines from
`0x800A2718`), written up in ACG1PLUS `docs/research/missions/moa/enemy-units.md` §8c-ally and the spec
`moa-m12.json`. Times: 22 game steps = 1 second. Since chat 4f each radio line stays as long as on the disc (its typing, at least 31 steps, and its voice; docs/missions/RUNNER.md "Radio"), and lines said meanwhile wait their turn.

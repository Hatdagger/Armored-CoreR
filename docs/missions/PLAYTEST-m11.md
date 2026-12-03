# Play-test: Attack Terrorists (Master of Arena mission 11)

Played from its spec since chat 4m (2026-12-03), with the enemy-AC player (pieces 1-3: #256, #257, #258; piece 4,
being hit: chat 4n).
Compare with the real game where you can. Each line: what to do, what should happen, what would be wrong. Times
are in seconds (22 game ticks to a second).

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-11`
(straight into the mission). The import has to be from chat 4m or later (it refreshes itself): the log says
`mission 11: 2 enemy-AC record(s), 5 weapon(s) armed`. If it says fewer weapons, re-import your disc.

This mission was also flown in the sandbox on the real map (no pictures of it are kept). Everything marked *seen*
happened there; what a person has to judge is in "Tell me how these compare" at the end.

## The mission in one line
Two enemy ACs, **Goldy** and **Super Bow**, both four-legged. Destroy both. Nothing else on the map.

## Their weapons (from their records on the disc)
| | Goldy | Super Bow |
|---|---|---|
| Gun | AW-RF105's shot, **two at once** (one per arm), 18 ticks between pairs | WG-HG512's shot, one at a time |
| Missiles | WM-PS-2's: builds **3 locks**, waits for all 3, all 3 leave together | WM-SMSS24's (they go **straight up**, then over onto you): up to 4 locks, one a tick |
| Cannon | none | WC-01QL's shot (energy), pushes Super Bow back each time |
| Blade | none | none (it has one in its record, but its reach is 0) |

Each AC holds one weapon at a time and changes every few seconds (Goldy: gun 4 s / missiles 6 s; Super Bow: gun 8 s,
missiles 6 s, cannon 5 s at least).

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | Start the mission | "Combat system engaged." Both ACs stand far off on one side (about 9,000 away). About 1.5 seconds before you can move (*seen*) | they start on top of you |
| 2 | Read the radio | Ideal: "An AC? ...", Superb Hunter: "Either way...", Lana: "Two AC's? ...", Lana: "AC identifications verified, as Goldy and Super Bow...". About 5.5 seconds apart (*seen*) | lines on top of each other |
| 3 | Watch them come in | Far away they mostly **fly** toward you (a short crouch, then up) or glide in on the ground; one usually comes in low and fast, the other hops (*seen*: Super Bow glided in to about 800 from you in 15 seconds, Goldy flew and landed several times) | they stand still; they walk like bipeds |
| 4 | Let them get close (under about 3,500) | They only **back off** (walk or fly away) and come back when farther out | they push into you and stay there |
| 5 | Stand still in front of Goldy while it holds its gun | Two shots at once, one from each arm, then a pause of about 0.8 s. Up close one of the pair often misses beside you (both arms aim along one line) | one shot at a time; endless stream |
| 6 | Stand in front of Goldy while it holds its missiles | No missiles until it has looked at you for about 2 seconds (3 locks); then **three** leave together | missiles one by one; missiles with no lock time |
| 7 | Step out of its sight (behind it, or far to one side) while it is locking | It loses its locks and starts again | it fires anyway |
| 8 | Super Bow's missiles | They leave **straight up**, then turn over and come down at you, one a tick, up to 4 | they fly straight at you from the launcher |
| 9 | Super Bow's cannon | Energy shots, **often**: two ticks after a shot it can fire again, and it does about half the ticks it is ready, so several a second while you are in its sights. Each shot pushes Super Bow back hard (about its own top glide speed) (*seen*: standing still, about 2,000 AP a second while it was close) | see "Tell me" 1 |
| 10 | Get hit | Hits push you (the shots' impact); you lose half of what the same shot would take in the arena (missions' rule) | no push; full arena damage |
| 11 | Hide behind a wall | Guns and missiles still fire at you (the game's ACs don't check walls); the wall takes the shots | they wait for you to come out |
| 12 | Destroy one of them (13,000 AP) | It explodes; the other carries on. Nothing else happens yet | the mission ends |
| 13 | Destroy the other | "Battle over. Combat system disengaged." and the mission ends complete; **both** Goldy (arena rank 28) and Super Bow (rank 24) are marked beaten (*seen*: with the trace's switch) | only one marked; no ending |
| 14 | Another run: destroy one, then lose | Neither is marked beaten (the game marks them only when both are destroyed) | the one you destroyed is marked |
| 15 | Let them destroy you | Mission failed the usual way (*seen*: standing still, about 18 seconds) | |
| 16 | Hit Goldy or Super Bow with a gun on the ground (chat 4n) | It is **knocked back**, away from the shot, and slides for about 0.7 s, playing a hit animation (from the front, back or a side); then goes on with what it was doing (*seen*: Goldy, on each rifle hit) | no reaction at all |
| 17 | Hit one while it flies | It is pushed and keeps flying (*seen*) | it stops in the air |
| 18 | Keep firing at one | About 1 time in 3 it changes what it is doing at once (steps aside, backs off, takes off) | it never reacts to being shot at |

## Not played yet (on purpose)
- No dust, flames or sounds of their own. (Being hit: played since chat 4n, lines 16-18.)
- Where their shots leave from is a stand-in: ACR's enemy ACs have no skeleton yet, so the arms, the missile pod
  and the cannon are points on their body.

## Tell me how these compare with the real game
Nothing on the disc settled these; they are what our version does today.
1. **Super Bow's cannon rate (line 9).** The disc's cannon routine waits the cannon table's +5 after each shot
   (`0x800A5140`), and that is 2 ticks for every cannon but the grenade type, with a fire chance of 121 in 256 a
   tick. In our version that makes it the deadliest thing in the mission. Is the real one that fast?
2. **How hard their hits push you (line 10).** Standing still you get shoved a long way (5,000 units in 15 seconds
   in the sandbox). Too much?
3. **Do they come at you the same way (lines 3, 4)?** Flying in far, backing off near.
4. **Their missiles' start (lines 6, 8):** Goldy's three leave toward you, fanned a little; Super Bow's go straight
   up. The real launch directions come from their models, which we don't have yet.
5. **Knock-back (lines 16-18):** with a fast gun, Goldy spends most of its time sliding back (each hit starts the
   0.7 s slide again). The disc does restart it on every hit with impact. Does the real Goldy get pinned like that?

# Play-test: Defend Submarine (Master of Arena mission 1)

Played from its spec since 2026-12-02 (night). Every piece was built in chat 4h; the spec was copied in and flown
with no screen the same night (`claude/headless-testing.md`), which found and fixed the two things under "Found
while flying it" below. Compare with the real game where you can. Each line: what to do, what should happen, what
would be wrong.

The story lists it from chapter 5. To fly it at once: start the game with `ACR_MISSIONS_ALL=1`, or
`ACR_MISSION=MOA-01`.

## The mission in one line
A cruiser comes alongside your broken-down submarine. Destroy its three guns, keep the submarine in one piece
until the repairs are done, then be standing on the submarine.

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | Start the mission | You come up on the lift through the open hatch and stand on the deck, facing the tower. "Combat system engaged." About 10 seconds before you can move | you start inside the hull; you start in the sea |
| 2 | Read the radio while you wait | Three lines, one after the other: "Unidentified units detected behind us." / "Enemy battle cruiser detected on intercept course. Be careful." / "Our submarine cannot submerge due to engine failure..." | a line cuts another short; none come |
| 3 | About 1.5 seconds after you can move | Lana: "Your AC will be impossible to recover should it fall into the ocean. Avoid this situation at all costs." | no line |
| 4 | Stand on the lift and press the blade button, or bump it | Nothing: the lift stays up for the whole fight (your decision, 2026-12-02) | it goes down with you |
| 5 | Watch the cruiser (it starts far off to one side) | It sails in, slows when it reaches the submarine's middle, and stays alongside, drifting a little back and forth | it sails past; it stops far away |
| 6 | Watch its three guns | Two cannons and one missile launcher (6 missiles a volley). They fire at you **and** at the submarine | they only ever fire at you |
| 7 | Watch the helicopters | They fly about 1,500 to 2,500 above the sea, weave around you, fire their gun in bursts of 20, and now and then stop over you and drop 8 bombs | they fly through the sea; no bombs |
| 8 | Stand still on the deck under fire for a while | Hits shove you. Left alone long enough you get pushed off the side | you never move (tell me: how hard the helicopters push is from the disc's numbers, but check the feel) |
| 9 | Destroy one of the cruiser's guns | Its wreck stays on the cruiser where the gun stood, smoking, and rides along with the ship | it vanishes; the wreck is left behind in the sea |
| 10 | Jump across and stand on the cruiser | While you stand on it the guns and helicopters stop picking you and fire at the submarine instead | they keep firing at you |
| 11 | Destroy all three guns | About 4.5 seconds later: "Repairs are almost complete. Please hold them off awhile longer." About 30 seconds after the last gun: "Repairs complete. We will be submerging now. Please return to base." | lines missing; they come at once |
| 12 | After "Repairs complete" has gone from the screen, stand on the submarine's deck | "Battle over. Combat system disengaged." Mission complete, reward 34,000 C | it never ends; it ends while you are in the air above the deck or on the cruiser |
| 13 | Same, but stay in the air (boost over the deck) or stay on the cruiser | It does not end until you land on the submarine | it ends |
| 14 | **The sea.** Walk off the deck | "Mission failed" at once | you can walk on the water; nothing happens |
| 15 | **The hull, middle or back piece.** Let them shoot the submarine until a piece goes (30,000 points each; quickest to see with the test switch below) | The piece disappears, leaving a gap you can fall through. Small explosions around it for about 2 seconds, one big one, then dark smoke from that spot for the rest of the fight. The mission goes on | the mission fails; no explosions or smoke |
| 16 | **The hull, the piece under the tower** (the front one) | The same explosions; about 2 seconds after it breaks, "Mission failed" | it goes on; it fails the instant it breaks |
| 17 | **Out of area.** Ride the cruiser, or boost, far from the submarine | About 10,000 units out: "Out of area. Combat halted." and failed | nothing |

## Found while flying it (fixed the same night)

- **The mission could not be won on the real map.** The win needs you to stand on one of the hull's three pieces.
  The engine asked "which map section is the player in", and that search never answers with a moving piece, so
  on the real map it always said the big section around the submarine. It now asks "whose floor is under the
  AC", as the game does. The same mistake made line 10 (the cruiser) never true. Only the made-up test map had
  hidden this. Notes: `RUNNER.md` "Standing on a piece".
- **The hull's explosions and smoke** were the last thing the spec asked for that wasn't played. They are now
  (line 15).

## Things to check against the real game (guesses)

- **Winning from the lift.** Here, standing still on the raised lift already counts as standing on the submarine
  (the lift's top is level with the deck, and the deck is found first). On the real game, do you have to step
  off the lift first?
- **The big explosion doesn't hurt.** On the disc it has a blast (attack 5,000); how far it reaches isn't read,
  so it is not played. Tell me if you get hurt standing near a piece that goes on the real game.
- The sizes of the explosions and of the smoke are matched by eye.
- Whether the lift has fully arrived when you get the controls (here it finishes in the first moments).

## What is not there yet (known, not bugs)

- The two films (the intro's three camera shots, the submarine going down). Their radio lines and what they move
  are played; after the hull is lost you get "Mission failed" without the film.
- Sounds and music of the mission (the engine's numbers aren't matched to your import's sounds yet).
- A helicopter that is destroyed explodes where it is; its fall and crash aren't played. It flies through walls.
- The cannons' special sight-line rule on the cruiser.

## Test switches used for the checks above

`ACR_MISSION=MOA-01` flies it at once. `ACR_MISSION_WATCH=1` logs once a second which section you are in and
which one you stand on. `ACR_UNITS_DOWN_AT=3000` destroys every enemy unit 3 seconds after you get the controls
(the guns: line 11). `ACR_BREAK_AREA=3000:55` breaks the hull's middle piece 3 seconds in (56 the front, 54 the
back: lines 15 and 16). `ACR_HOLD=1,0,0,0,0 ACR_HOLD_FOR=1500` walks forward for 1.5 seconds, then stands.

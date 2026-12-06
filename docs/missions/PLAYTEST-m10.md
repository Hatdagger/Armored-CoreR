# Play-test: Board Spaceship (Master of Arena mission 10)

Played from its spec since chat 4s (2026-12-03), with the indoor flyers (new) and the enemy-AC player (William).
Compare with the real game where you can. Each line: what to do, what should happen, what would be wrong. Times
are in seconds (22 game ticks to a second).

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-10`
(straight into the mission).

This mission was flown in the sandbox on the real map (the player moved by test switches; no pictures are kept).
What is marked *seen* happened there.

## The mission in one line
Climb the derelict spaceship (it stands on end) and reach the research team's spot. The Raven **William** (rank 15)
is aboard; you don't have to destroy him. Indoor flyers and wall turrets are in the way.

## Checklist
1. **Start.** A short freeze and "Combat system engaged", as most missions.
2. **About a second in**, Lana: the ship came to rest vertically, watch your footing. Once only. *Seen.*
3. **The indoor flyers.** They hover low over the floor (a few hundred units), circle you and fire. Two modes that
   swap now and then (about every 4.5 seconds, a coin flip): bursts of 5 gun shots, or they turn straight to face
   you and fire 3 energy shots. *Seen (flying and firing).* Wrong: flying high up, or never stopping to face you.
4. **Near William.** When you first enter the area near him, Lana: the pilot is William, ranked 15th (about a
   second later), then: attack him at once (about 6 seconds later). They keep coming if you back out. *Seen.*
5. **Destroy William** (optional). Nothing is said; he is marked beaten (rank 15). If you kill him before Lana's
   second line, that line is dropped. *Seen.*
6. **The spaceship.** Reach the research team's spot: your controls stop answering for about 2 seconds, then
   the survivor's three lines ("Are you one of us?", thanks, the enemies are a corporation's investigation team)
   one after another, everything held, then "Battle over. Combat system disengaged." and mission complete.
   *Seen* (before the lines were added; the lines are checked by the tests).
7. **No other way to lose** than being destroyed: no time limit, no "out of area" on this map.

## Tell me how these compare with the real game
- The flyers' energy shots look like ordinary shots here (the real one is a special energy shot nobody has
  matched to a player weapon yet).
- The flyers fly through walls (as the submarine mission's helicopter does).
- The ending's three lines now show before "Battle over" (your choice, 2026-12-04). In the real game they show over
  the closing film: does "Battle over" come after the film there too?
- William has no blade and doesn't kneel to fire (true of every enemy AC so far).

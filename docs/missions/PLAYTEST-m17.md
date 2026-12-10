# Play-test: Defend Laboratory (Master of Arena mission 17)

Played from its spec since chat 4v (2026-12-07). Not flown on the real map yet: everything below comes from the
code tests and the disc reading. Each line: what to do, what should happen, what would be wrong.

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-17`.

## The mission in one line
Enemy ACs attack the lab's gates two at a time, three times; then Hustler One shows up. Bring his AP to 0.

## Checklist
1. **Start:** a short freeze and "Combat system engaged".
2. **A few seconds later** the warning for Gate Three, and again a few seconds after it ends. Two ACs head for
   that gate. Wrong: the line three times, or the ACs wandering to another gate.
3. **Both down:** two more ACs, the warning for Gate One (twice). Then Gate Two (twice).
4. **Third pair down:** Hustler One appears near Gate Four, its warning once.
5. **First hit on Hustler One:** his line ("Why are you here?") once.
6. **His AP at 0:** he does not explode; he stays standing. His closing line, then "Battle over" and the win.
   Wrong: an explosion, or the mission not ending.
7. **Known stand-ins:** the closing film is skipped (you and he are moved to where it would leave you); the
   attackers never stop to hold position, as they sometimes do on the disc.

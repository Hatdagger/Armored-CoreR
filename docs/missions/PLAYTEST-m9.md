# Play-test: Enter Abandoned Mine (Master of Arena mission 9)

Played from its spec since chat 4v (2026-12-07). Not flown on the real map yet: everything below comes from the
code tests and the disc reading.

To get there: the MASTER OF ARENA folder when the story offers it, or start the game with `ACR_MISSION=MOA-09`.

## The mission in one line
Go down the mine, beat The Wolf, go through the gate he guards and pick up the container.

## Checklist
1. **About a second after control** the opening line.
2. **Reaching The Wolf's area:** his two lines, about 1 and 6 seconds after you enter. Leaving doesn't stop them.
3. **The gate behind him** says it can't be unlocked while he is up. Wrong: it opens.
4. **The Wolf down:** he leaves the arena list (rank 14); the gate now opens when used, and a line about a second
   after it opens.
5. **The container** behind the gate: use it (the blade button, facing it): "Battle over" and the win.
6. **The entrance gate** behind the start never opens. **The lift** (section 142) works as other lifts do (its own
   code was not read: report anything odd).

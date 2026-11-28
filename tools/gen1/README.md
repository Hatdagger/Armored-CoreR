# Gen 1 movement: checking the sim against the game's own code

These tools run Master of Arena's two-legged movement code in a MIPS emulator
and compare it with Armored-CoreR's sim. **Nothing from the game is in this
folder**: the engine is loaded from your own disc files at run time.

Needs: Python 3 with `unicorn` (`pip install unicorn`), an extracted Master of
Arena disc (`GG/COM/FDAT.T`, `GG/P*/PA*.T`, the boot program), the importer's
`motion/model-NN.toml` files, and the `acr_gen1_trace` program from the build.

| Tool | What it does |
| --- | --- |
| `emu_move.py <disc> <script> [--set N]` | The game's own trace for one pad script |
| `acr_gen1_trace <model.toml> <script>` | The sim's trace for the same script |
| `move_fullcmp.py <disc> <trace> <model.toml> <script> [set]` | Both, tick against tick |
| `move_suite.sh <disc> <trace> <model.toml> [set]` | The 41 named scripts |
| `move_fuzz.py <disc> <trace> <motion dir> <count> [seed] [sets...]` | Random scripts |
| `move_golden.py <disc> <set.toml> <scripts.txt>` | Records `tests/data/gen1_moves/golden.txt` |

Pad scripts: comma-separated `<ticks>:<buttons>`, buttons `U D L R` (d-pad),
`l r` (strafe), `X` (booster). Example: `2:,10:U,30:UX,6:U,20:`.

Two-legged animation sets are 0-71 except caterpillars (1-3, 57-62, 69-71) and
four legs (6, 40-47, 63-65), which use other handlers the emulator setup does
not cover yet.

What was found with them: `docs/feel/two-legs.md`.

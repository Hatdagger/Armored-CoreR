# Golden movement check (no disc needed)

- `made-up-set.toml`: an invented animation set. Nothing in it is from the
  game; only the file layout is the importer's.
- `scripts.txt`: 65 pad scripts (41 named, 24 random).
- `golden.txt`: what Master of Arena's own movement code does with that set
  and those scripts, tick by tick (the move made and the facing). Recorded
  with `tools/gen1/move_golden.py` from the owner's disc files. It holds no
  code and no data from the disc, only the resulting moves.

The `gen1_moves` test (`acr_gen1_trace --check`) runs the sim on the same set
and scripts and fails on the first tick that differs.

To record it again after changing the set or the scripts:

    python3 tools/gen1/move_golden.py <ma-disc dir> tests/data/gen1_moves/made-up-set.toml \
        tests/data/gen1_moves/scripts.txt > tests/data/gen1_moves/golden.txt

Background: `docs/feel/two-legs.md`.

# Changelog notes, one per pull request

Every pull request used to add its entry at the top of `docs/CHANGELOG.md`. Two
open PRs then always changed the same lines, so each merge on main put every
other open PR into conflict and its CI had to run again after the fix. Now each
PR adds its own file here instead, and no two PRs touch the same file.

## Adding a note

```
python3 tools/changelog/changelog.py new "What changed, in a few words"
python3 tools/changelog/changelog.py new "AC2's own warning beeps" --gen2   # Gen 2 PRs
```

That writes `docs/changelog.d/YYYYMMDD-HHMM-words.md` (the UTC time, so the
notes sort newest first) with the usual layout to fill in:

```
## 2026-12-17: [Gen2] AC2's own warning beeps

**Why.** ...

**Now.** ...

**Way back.** Revert the PR (...).
```

Rules (CI's `changelog` job checks them):

- One note per PR, with exactly one `## YYYY-MM-DD: title` heading, on the first line.
- The file name starts with the UTC time the note was written: `YYYYMMDD-HHMM-`.
- Gen 2 PRs start the title with `[Gen2]` (docs/GEN2-GATE.md).
- Don't edit `docs/CHANGELOG.md` in a PR. CI warns when a PR does.

## In the game and at release time

The game's MAIL ("THIS UPDATE ADDS OR CHANGES") reads the notes' headings as
well as the changelog's, newest first, so a note shows up in the next build
just as a changelog entry did.

When a release is made, `python3 tools/changelog/changelog.py assemble` moves
every note to the top of `docs/CHANGELOG.md`, newest first, and deletes the
note files. Commit that with the release. Old links such as "see
docs/CHANGELOG.md, 2026-12-17 ..." keep working: until a release, that entry
is the note here with the same heading.

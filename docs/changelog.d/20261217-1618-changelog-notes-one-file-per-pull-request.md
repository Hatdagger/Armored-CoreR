## 2026-12-17: [Gen2] Changelog notes: one file per pull request

**Why.** Every PR added its entry at the top of docs/CHANGELOG.md, so each merge on main put every other open PR
into conflict, and each fix meant another full CI run before it could merge. The owner approved one note file per
PR, gathered into the changelog at release time (2026-12-17).

**Now.** A PR adds `docs/changelog.d/<UTC time>-<words>.md` (`tools/changelog/changelog.py new "Title"`, `--gen2`
for Gen 2) instead of editing docs/CHANGELOG.md. The game's MAIL reads the notes' headings before the changelog's,
newest first, so update mail works as before. CI's new `changelog` job checks the notes and warns when a PR edits
docs/CHANGELOG.md. At release, `changelog.py assemble` moves the notes into docs/CHANGELOG.md. Rules:
docs/changelog.d/README.md, docs/DEVELOPING.md, docs/GEN2-GATE.md.

**Way back.** Revert the PR, then run `changelog.py assemble` first if notes were added since (or move them into
docs/CHANGELOG.md by hand), so no entry is lost.

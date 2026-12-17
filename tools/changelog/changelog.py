#!/usr/bin/env python3
"""Changelog notes, one file per pull request (docs/changelog.d/README.md).

Every PR adds its own note to docs/changelog.d/ instead of editing
docs/CHANGELOG.md, so two PRs never change the same lines and a merge on main
no longer makes every other open PR conflict.

  changelog.py new "Title of the change" [--gen2]
      Writes docs/changelog.d/<UTC time>-<slug>.md with the heading
      "## <date>: <title>" and the Why / Now / Way back headings to fill in.
  changelog.py check
      Checks every note: one "## YYYY-MM-DD: title" heading on its first line,
      a file name that starts with the UTC time. CI runs this on every build.
  changelog.py assemble
      Release time: puts every note at the top of docs/CHANGELOG.md, newest
      first, and deletes the notes. Commit the result with the release.
"""
import datetime
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
NOTES = ROOT / "docs" / "changelog.d"
CHANGELOG = ROOT / "docs" / "CHANGELOG.md"
NAME_RE = re.compile(r"^\d{8}-\d{4}-[a-z0-9][a-z0-9-]*\.md$")
HEAD_RE = re.compile(r"^## \d{4}-\d{2}-\d{2}: \S")
INTRO_END = "Newest first.\n"


def notes():
    """The notes, newest first (file names start with the UTC time)."""
    return sorted((p for p in NOTES.glob("*.md") if p.name != "README.md"),
                  key=lambda p: p.name, reverse=True)


def slug(title):
    s = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")
    return s[:50].rstrip("-") or "change"


def cmd_new(args):
    gen2 = "--gen2" in args
    args = [a for a in args if a != "--gen2"]
    if len(args) != 1:
        sys.exit('usage: changelog.py new "Title" [--gen2]')
    title = args[0].strip()
    if gen2 and not title.startswith("[Gen2]"):
        title = "[Gen2] " + title
    now = datetime.datetime.now(datetime.timezone.utc)
    path = NOTES / f"{now:%Y%m%d-%H%M}-{slug(title.replace('[Gen2]', ''))}.md"
    if path.exists():
        sys.exit(f"{path} already exists")
    path.write_text(f"## {now:%Y-%m-%d}: {title}\n\n**Why.** \n\n**Now.** \n\n**Way back.** Revert the PR.\n",
                    encoding="utf-8")
    print(path.relative_to(ROOT))


def cmd_check(_args):
    bad = []
    for p in notes():
        if not NAME_RE.match(p.name):
            bad.append(f"{p.name}: name must be YYYYMMDD-HHMM-words.md (UTC time the note was written)")
        lines = p.read_text(encoding="utf-8").splitlines()
        if not lines or not HEAD_RE.match(lines[0]):
            bad.append(f"{p.name}: first line must be '## YYYY-MM-DD: title'")
        heads = [l for l in lines if l.startswith("## ")]
        if len(heads) != 1:
            bad.append(f"{p.name}: one '## ' heading per note ({len(heads)} found)")
    for b in bad:
        print(f"::error file=docs/changelog.d::{b}")
    if bad:
        sys.exit(1)
    print(f"{len(notes())} changelog note(s) OK")


def cmd_assemble(_args):
    ns = notes()
    if not ns:
        print("no notes to assemble")
        return
    text = CHANGELOG.read_text(encoding="utf-8")
    cut = text.find(INTRO_END)
    if cut < 0:
        sys.exit(f"can't find '{INTRO_END.strip()}' at the top of docs/CHANGELOG.md")
    cut += len(INTRO_END)
    block = "".join("\n" + p.read_text(encoding="utf-8").strip() + "\n" for p in ns)
    CHANGELOG.write_text(text[:cut] + block + text[cut:], encoding="utf-8")
    for p in ns:
        p.unlink()
    print(f"moved {len(ns)} note(s) into docs/CHANGELOG.md")


def main():
    cmds = {"new": cmd_new, "check": cmd_check, "assemble": cmd_assemble}
    if len(sys.argv) < 2 or sys.argv[1] not in cmds:
        sys.exit(__doc__)
    cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    main()

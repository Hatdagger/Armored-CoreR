#!/usr/bin/env python3
"""Daily traffic log (2026-12-01).

GitHub keeps a repo's traffic (views, clones, referrers) for 14 days only.
The Traffic workflow runs this once a day and merges the numbers into CSV
files on the `traffic` branch, so the history is kept:

  views.csv      date, views, unique visitors
  clones.csv     date, clones, unique cloners
  referrers.csv  day logged, site, views, uniques (GitHub's 14-day totals)
  downloads.csv  day logged, release, file, total downloads

Usage: traffic_log.py OUT_DIR   (needs GH_TOKEN with Administration: read
and GITHUB_REPOSITORY=owner/repo)."""
import csv, datetime, json, os, sys, urllib.request

REPO = os.environ["GITHUB_REPOSITORY"]
TOKEN = os.environ["GH_TOKEN"]
OUT = sys.argv[1]
TODAY = datetime.date.today().isoformat()


def api(path):
    req = urllib.request.Request("https://api.github.com/repos/" + REPO + path,
                                 headers={"Authorization": "Bearer " + TOKEN,
                                          "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req) as r:
        return json.load(r)


def read(name):
    path = os.path.join(OUT, name)
    if not os.path.exists(path):
        return []
    with open(path, newline="") as f:
        return list(csv.reader(f))[1:]


def write(name, header, rows):
    with open(os.path.join(OUT, name), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)


def daily(name, kind, key):
    """Per-day counts: GitHub's latest numbers replace a day already logged
    (the newest day is still partial the first time it is seen)."""
    rows = {r[0]: r for r in read(name)}
    for d in api("/traffic/" + kind + "?per=day")[kind]:
        day = d["timestamp"][:10]
        rows[day] = [day, d["count"], d["uniques"]]
    write(name, ["date", key, "uniques"], [rows[k] for k in sorted(rows)])


def snapshot(name, header, new):
    """One row per item per day logged; today's rows replace any from an
    earlier run today."""
    rows = [r for r in read(name) if r[0] != TODAY] + [[TODAY] + n for n in new]
    write(name, header, rows)


os.makedirs(OUT, exist_ok=True)
daily("views.csv", "views", "views")
daily("clones.csv", "clones", "clones")
snapshot("referrers.csv", ["logged", "site", "views", "uniques"],
         [[r["referrer"], r["count"], r["uniques"]] for r in api("/traffic/popular/referrers")])
snapshot("downloads.csv", ["logged", "release", "file", "downloads"],
         [[rel["tag_name"], a["name"], a["download_count"]]
          for rel in api("/releases?per_page=100") for a in rel["assets"]])
print("traffic logged for", TODAY)

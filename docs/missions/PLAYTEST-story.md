# Play-test: Master of Arena's story (chapters, mail, the end)

Built in chat 4d (2026-12-02); the rules are in docs/MISSIONS.md "Master of Arena's story" and
`src/gen1/acr_gen1_moa_flow.h`, every one read from your disc. Compare with the real game where you can. Each
line: what to do, what should happen, what would be wrong. Use a **new save** (or a copy) for this.

Your import gets MoA's mail on the first start with this build (`missions/mail-moa.toml`). If MAIL stays empty,
re-import your disc.

## Checklist

| # | Do this | Should happen | Wrong if |
|---|---|---|---|
| 1 | New game, open the MASTER OF ARENA mission folder | Only **Eliminate Fugitive** is offered | other missions are listed |
| 2 | Open MAIL | Lana's first mail ("Request") is there, marked NEW MAIL | no mail; a later mail already |
| 3 | Win Eliminate Fugitive | Back at the hub the list changes to what chapter 1 offers; Eliminate Fugitive is gone from it | the same list; Eliminate Fugitive still offered |
| 4 | Fail a mission (any, another time) | It stays in the list; the chapter doesn't move | it disappears |
| 5 | Win missions until chapter 5 (a new game gets there with its fifth mission win) | 50,000 C more, and one part in your garage: the one the PROGTECH mail of that moment shows | no money; no part; the part comes twice |
| 6 | In chapters 5-7, win arena fights against MASTER OF ARENA opponents you never beat before | Each first win counts 2 story points (4 per mission won). At 32 points you jump to chapter 8, where only **Assist Marine Lab** is offered | the story gets stuck with nothing to play; beating the same opponent again counts |
| 7 | Chapters 9-12 | At 54 points, chapter 13 (after a mission or an arena fight) | |
| 8 | Reach chapter 14 | 50,000 C and the second gift part, again as its PROGTECH mail says | |
| 9 | Chapters 14, 16, 18, 20 | The story moves on only once your MASTER OF ARENA rank is 10 / 7 / 4 / 2 **or better** (your decision: the disc wants that exact rank with a climbing lock ACR doesn't have) | it moves on at a worse rank |
| 10 | Read MAIL along the way | MoA's 20 mails arrive as the story reaches them, in order, each once; the two PROGTECH gift mails show their part's picture | missing, doubled, out of order |
| 11 | Win **Enter Factory** | The **Final Mission** starts at once: no income and expense report in between, and no report after the Final Mission either | the report shows; you go back to the hub first |
| 12 | Win the Final Mission | An ending screen (a stand-in for now: the disc fades in two pictures over 600 frames; which ones isn't read yet), then the game is finished and the arena changes (docs/ARENA.md) | no ending; the arena unchanged |
| 13 | After the ending, open the mission folder | **Every** mission is offered again, the Final Mission too (your decision; the disc offers nothing more). Playing them no longer moves the story | an empty list; the story moves |
| 14 | Quit and load the save | Chapter, points, finished, and mail are as you left them | the story starts over |
| 15 | Start the game with `ACR_MISSIONS_ALL=1` | All 20 missions listed, whatever the chapter (testing only); without it, the story list comes back and the save still works | the save breaks |

## Not in yet (known, not bugs)
- The ending's two pictures (menu `0x800ABE38`).
- The arena rank raised to 30 at chapter 5 and to 15 at chapter 14, the arena's climbing lock, the guest arena at
  19 missions won, the main-arena rank set to 1 at the end.
- Split screen doesn't chain Enter Factory into the Final Mission.

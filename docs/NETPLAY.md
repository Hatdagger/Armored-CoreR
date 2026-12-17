# Netplay

1v1, or two players in co-op against 1 or 2 AI ACs, over the network,
with **rollback** (as modern fighting games do).
Started 2026-11-19, branch `gen1-netplay`. Priority agreed with the user:
rollback first (1v1 and co-op, where precision matters), then delay-based
lockstep for LAN, then a host-runs-the-game model for bigger matches.

## Playing

Both players need the **same build** of the game (the network page shows
THIS GAME: BUILD n; a different build is refused with both numbers, and
its host is listed as DIFFERENT BUILD): update both under SYSTEM >
SETTINGS > UPDATES.

Both PCs need the same disc imported (the game checks and refuses the
match with a message if the part, animation or stage files differ). Each
player flies their own garage build.

Two settings change what a fight computes, so online both PCs use the
standard ones whatever each has set: MAP SIDE is always AS ON DISC and the
co-op AI ACs always fly the original AI (there is no AI setting since
2026-12-03). Before 2026-11-30 a different MAP SIDE on the two PCs put
the match out of step at its first check (step 60).

In the game: **NETWORK** on the main menu.

- **HOST A MATCH** (pick the mode, AI pilot, stage and input delay first
  with left / right): waits for player 2 and shows this PC's address.
  - **MODE**: VS (the two of you against each other), CO-OP against 1 AI,
    or CO-OP against 2 AI.
    Or ROGUE ARENA CO-OP: the host's Rogue Arena co-op run, played
    together ([ROGUE-ARENA-COOP.md](ROGUE-ARENA-COOP.md#online)); its
    stages are picked in the run.
  - **AI PILOT**: the AI's style in co-op (BALANCED, AGGRESSOR, SNIPER,
    DUELIST, EVASIVE: the AC1Recomp AI card presets).
- **GAMES ON YOUR NETWORK**: hosts on the same network (or another copy on
  this PC, shown as THIS PC) appear by themselves; pick one to join.
  DIFFERENT DATA means that host imported other disc data; CO-OP marks a
  co-op host.
- **JOIN BY ADDRESS**: for a host that isn't listed. With a controller,
  left / right and A pick the characters (DEL, JOIN at the end); with a
  keyboard, type it and press Enter.
- After the match, Esc (or Back on a controller) returns to the main menu.

Hosts announce themselves once a second by UDP broadcast on port 7778
(and to this PC itself); the match uses port 7777.

Or skip the menu: on Windows, next to `armored-corer.exe`:

- **`host-match.bat`** on one PC: hosts as player 1 and shows the address
  to give the other player.
- **`host-coop.bat`** instead hosts co-op against 2 AI (add `--coop 1` for
  one, `--ai sniper` for another AI style).
- **`join-match.bat`** on the other: asks for that address (just Enter for
  two copies on the same PC).

The first time, Windows may ask whether Armored-CoreR may use the network:
allow it on private networks.

From a terminal instead:

```
armored-corer --host                  (port 7777; --host 8000 for another)
armored-corer --join 192.168.1.20     (or 192.168.1.20:8000; 127.0.0.1 = this PC)
```

Host options: `--stage 27` (Green Silo, the default), `--stage 39` (Ocean
Platform), any of the Arena's eight stages (25, 36, 22, 26, 29, 32 too), `--stage 0` (open test floor); `--net-delay N` input delay in
steps (default 1); `--coop 1` or `--coop 2` co-op against that many AI,
with `--ai balanced|aggressor|sniper|duelist|evasive`; `--rogue-coop`
Rogue Arena co-op (the host's run).

Testing a bad connection (each side's own sending, so use it on both):
`--net-lag 50` (ms each way), `--net-jitter 20`, `--net-loss 5` (percent).

Testing the desync screen: `ACR_NET_TEST_DESYNC=1` on one copy starts
player 2 7 AP short on that copy. Both show OUT OF STEP, FIRST DIFFERENT
AT STEP 60, then "AT START: P2 WEAPONS" and "DIFFERENT: P2 WEAPONS".
When checking netplay with two copies on one PC, give each its own
settings (`ACR_SETTINGS=file`, or its own `XDG_DATA_HOME`): two copies
sharing one settings file hid the 2026-11-30 desync.

On screen: each PC shows its own player full screen. Rounds are two
minutes; the next one starts by itself 5 seconds after a round ends (the
round count and wins show under the result). F1 shows the connection line
(ping, input delay, how many corrections rollback made and the deepest).
Messages: WAITING FOR THE OTHER PLAYER, THE OTHER PLAYER LEFT, CONNECTION
LOST, and OUT OF STEP (DESYNC) if the two PCs ever disagree. During netplay
the test keys that change the fight (parts, AI, stage, step rate, reset)
are off. Esc quits.

Two copies on one PC: only the window you clicked last reads the keyboard.

### Co-op

3 or 4 players: NETWORK > HOST > BIG MATCH > MODE CO-OP ARENA (2-4 players against as many copies of one arena
opponent) or CO-OP Cnn (our missions), see [BIG-MATCHES.md](BIG-MATCHES.md).

You (player 1, the host) and player 2 are one team; the AI ACs the other.
For now the AI ACs fly copies of your builds (the first AI player 1's, the
second player 2's), in dark grey and red; the Arena's rankers come later.
The round is the usual two minutes: a team loses when all its ACs are down
(or out of the area); at time up the team with more AP left in total wins.

- **Targets**: your FCS only ever locks on enemies (rules from the user):
  - the enemy you're on stays your target while it's in the sight, even
    when another enemy crosses in front of or behind it;
  - starting a lock with two enemies in the sight side by side: the closer;
  - **switch target**: tap Back / Select (keyboard X) for the next enemy in
    the sight, near to far and round again. With only one gun or missile
    (the blade aside), weapon switch (Triangle / Y, Tab) does it too;
  - with no enemy in the sight: the nearest enemy (its AP at the top, the
    red dot on the radar). A new target drops the locks.
- **Leaving online**: Back + Start on a controller (Back alone switches
  target now), Esc on the keyboard.
- **Friendly fire is on**: shots, missiles and the blade hit a teammate in
  the way. Missiles keep the enemy they were fired at.
- **On screen**: your teammate's name over their AC; on the radar your
  target is red, other enemies orange, your teammate light blue.

### Gen 2 ACs (Gen 2 builds only)

Added 2026-12-17 (Phase B step B5). In the ACR Gen 2 test app, a player whose GEN 2 GARAGE > AC DATA > VERSUS AC
says GEN 2 flies that Armored Core 2 AC in an online VERSUS, as in split screen: AC2 movement and weapons, the AC2
HUD, **R3 = OVER BOOST** (L3 with DUAL ANALOG; F12 on a keyboard). The other player may fly Gen 1 or Gen 2.

- Both PCs need the same Armored Core 2 import as well as the same Master of Arena one. Each PC builds the other
  player's AC from its parts and checks it against theirs; if they differ: "THE TWO PCS BUILD DIFFERENT GEN 2 ACS".
- AC2's VS stages (AC2 VS ARENA 1-8, AC2 VS MAP 1-6) are in the online stage list when imported.
- How: the AC2 bodies live inside the match (`rules.ext`, `src/gen2/acr_gen2_vs.h`), so rollback saves and replays
  them and the desync check covers them (each fighter's MOVEMENT section). The AC2 maths are floats built without
  fused multiply-adds, so different CPUs agree. Gen 2 builds speak link protocol 9 and never link with older ones.

## How it works

- `src/gen1/acr_gen1_match.{h,c}`: the fight plus the round around it
  (clock, knock-out, result, next round) in one struct that is copied
  whole: the snapshot. Integer only; a field-by-field hash checks two
  machines agree.
- `src/net/acr_rollback.{h,c}`: no sockets or clocks (ports to the Xbox's
  System Link later). Each step: our pad now, the other player's pad if it
  came, else a guess (their last pad, one-step presses left out). A late
  pad that differs from the guess: load the snapshot before it, run the
  steps again. Pads are 7 bytes since 2026-11-30 (rollback version 3: 3
  bytes of buttons and the four shaped stick axes, docs/DUAL-ANALOG.md; a
  Classic pad sends the axes as 0), at most 32 to a packet so a packet
  stays under the link's 256 bytes; every packet repeats the pads the other
  side hasn't confirmed, so lost packets cost nothing. At most 12 steps
  past the other player's last pad (then wait); the PC running ahead skips
  a step now and then (frame advantage). Every 60 steps, once both
  players' pads up to there are final, both sides send a hash of the
  match; a mismatch is shown.
- `src/platform/sdl3/net_link.{h,c}`: UDP (Windows and Linux), the
  connect handshake (HELLO / WELCOME / REFUSE / READY), the data check
  (hash of the import's `parts`, `motion` and the stage's folder, line
  endings ignored), pings, and the fake lag / jitter / loss for testing.
  Protocol version 8 (2026-12-15): each player's emblem picture goes to
  the other as a menu message once linked (`src/net/acr_emblem_wire.h`,
  docs/CHANGELOG.md), so the other AC wears it; GRAPHICS > PLAYERS'
  EMBLEMS hides them.
  Protocol version 7 (2026-11-30): 7-byte pads, so a build from before
  is refused at the handshake rather than dropping every pad.
  Protocol version 4 (2026-11-25): pilot names in HELLO and WELCOME, the
  Rogue Arena co-op mode in WELCOME and the beacon, and menu messages
  ("ACRM", `src/net/acr_msg.{h,c}`: whole messages in order, sent again
  until they arrive) for Rogue Arena co-op's screens between fights.
- Co-op: the battle takes up to 4 ACs (`battle.count`, per fighter `team`
  and `target`, picked every step by `acr_gen1_battle_retarget`; count 0
  is the old 1v1). The AI pilots run **inside** `acr_gen1_match_step`
  (`rules.ai_mask`, `rules.ai[]`, `rules.ai_seed` from the host's seed),
  so both PCs run identical AI and rollback replays it; only the two
  players' pads go over the network. WELCOME carries the mode and AI
  style (protocol version 2).
- `tests/test_rollback.c`: a snapshot replays exactly; whole matches over
  simulated networks (LAN; 40 ms + jitter, 2% loss; 90 ms, 5%; 120 ms,
  20% loss) end identical on both sides and identical to a plain run of
  the same controls; different data on one side is caught at the first
  check. The same for co-op against 2 AI and 1 AI.
- `tests/test_gen1_battle.c`: 3- and 4-AC fights (targets are enemies,
  friendly fire, missiles keep their target, the blade seeks enemies,
  results by team).

## Open lobbies

Added 2026-12-01 (owner: "connections should still be peer to peer and a list of open lobbies should just
work"). NETWORK > ONLINE now lists **OPEN LOBBIES** above JOIN WITH A MISSION BRIEFING: every host waiting
online, refreshed every 3 seconds, joinable ones first (DIFFERENT BUILD / DIFFERENT DATA marked, as on the LAN
list). Pick one and the match starts: no codes to pass around.

- **Hosting:** HOST ONLINE lists you by itself as soon as the briefing is ready (same address: STUN, or the
  router's via UPnP). The host screen says LOBBY: LISTED. The briefing still works alongside it, for a friend
  who'd rather use it, or when the lobby server can't be reached.
- **Joining:** the link goes straight to the host's address, like a briefing, and tells the host ours through
  the relay. The host's PC then sends to us five times a second ("punching", what the read-back did by hand),
  so a router that blocks strangers lets us in. The joiner sees JOINING <AC>'S LOBBY; no URGENT MISSION REQUEST.
- **Same home:** two PCs behind the same internet address are given each other's LAN address by the relay
  (most routers can't loop back to their own internet address).
- **Closing:** the lobby comes off the list when the match starts, the host cancels or quits, or (a crash) 45 s
  after its last beat.
- **Still peer to peer.** The relay (`relay/`, a Cloudflare Worker with a D1 database, set up as in
  `relay/README.md`) only swaps addresses. Matches never go through it.

Code: `src/platform/sdl3/net_relay.{h,c}` (requests on their own thread: the system's curl on Windows / Linux,
`Relay.java` over JNI on Android), `src/platform/sdl3/net_lobby.{h,c}` (list, host, join), the rows in
`net_menu.c`, the LOBBY line in `brief_draw_host`, and the glue in `main.c` (look for `lobby_`).

Testing (`relay/README.md` for the relay on its own):
```
node relay/dev_server.mjs 8787                           # the relay on this PC
ACR_RELAY=http://127.0.0.1:8787 ACR_NET_STRICT=1 armored-corer --host-online   # note "listed as lobby <id>"
ACR_RELAY=http://127.0.0.1:8787 armored-corer --join-lobby <id>
```
`--join-lobby ID` looks the lobby up on the relay and joins it (test switch, like `--join-brief`). With
`ACR_NET_STRICT=1` the host drops anything from an address it hasn't sent to, so the match only starts because
the lobby told the host who to punch for. Checked 2026-12-01 on two copies (strict host): listed, joiner seen,
punched, match started on both with every part the same, lobby closed; a plain `--join` to the same strict
host never got in. (In this sandbox the software GL driver hung when curl started with its worker threads on;
`LP_NUM_THREADS=0` avoids it. Real drivers don't do this; the updater starts curl the same way.)

**Way back.** Remove `net_lobby.c` and `net_relay.c` from `ACR_GAME_SOURCES` and their calls in `main.c`,
`net_menu.c` and `net_brief_ui.c` (all marked with "lobby"), or simply build with `-DACR_RELAY_URL=`: the
screens then say there is no lobby server and everything works by briefing as before.

## Quick match

Added 2026-12-17. NETWORK > LOBBIES has two rows under the list: **QUICK MATCH: VERSUS** and **QUICK MATCH:
CO-OP** (the two of you against 2 AI ACs). One press finds someone; nobody to pick, no codes.

1. **Look.** The open lobbies are read. A joinable quick lobby of the same kind (same build and data) is joined at
   once.
2. **Wait.** None: this PC lists its own quick lobby (relay `mode` 4 = versus, 5 = co-op; not shown on the LAN,
   whose players would land in the hubs) on a random stage this import has, and waits. The screen counts the
   seconds. Two players who pressed at the same moment both host: each keeps reading the list, and the one whose
   lobby id is larger joins the other. A join that fails (the lobby closed, or no link in 12 s) hosts instead.
3. **Found.** The classic direct match starts at once, no hubs: versus, or co-op against 2 AI (copies of your two
   builds), two-minute rounds, intro titled QUICK MATCH / QUICK CO-OP. Versus is a normal online 1v1; co-op fights
   (four ACs) are never recorded for AI pilot training.
4. **Nobody in 30 s** (or no lobby server, or the link can't open): the fight starts offline with an AI, always
   labelled "(AI)":
   - versus: an AI ghost pilot, a Community Arena player's build, paint and trained pilot when this PC has the list
     (intro QUICK MATCH: AI GHOST), else a random arena AC (QUICK MATCH: VS AI);
   - co-op: an AI wingman (a random arena AC, "WINGMAN <PILOT> (AI)", on your team) with you against 2 arena ACs
     (intro QUICK CO-OP: AI WINGMAN).
   Two minutes, a random stage. Booked nowhere (`g_rogue_fight` 7: no ladder, credits, record or rankings) and
   never recorded for AI pilot training (the recorder only takes the Arena and versus). Afterwards you are back on
   NETWORK with the result at the bottom ("... NOTHING BOOKED.").

A lobby from a quick match is tagged QUICK on the LOBBIES list; picking it by hand also starts the direct match.

Code: `src/platform/sdl3/quick_match.{h,c}` (the steps and the screen text), `arena_quick_ghost` in `arena.c`,
the rows in `net_menu.c`, `net_found.quick` and `lobby_host_id` in `net_lobby.c`, the glue in `main.c` (look for
`quick`). No relay change: lobbies already took modes 0-9.

Testing (two copies on one PC, as checked 2026-12-17 at 640x480):
```
node relay/dev_server.mjs 8787                    # the relay
python3 stun.py                                   # any STUN answerer on 127.0.0.1:3478 (the sandbox has no internet STUN)
ACR_RELAY=http://127.0.0.1:8787 ACR_STUN=127.0.0.1:3478 ACR_QUICK=vs armored-corer <import>            # copy 1 (own HOME)
ACR_RELAY=http://127.0.0.1:8787 ACR_STUN=127.0.0.1:3478 ACR_QUICK=vs armored-corer <import> --guest-port 7791   # copy 2, a few s later
```
`ACR_QUICK=vs|coop` opens NETWORK from the hub and presses QUICK MATCH once (with `ACR_NO_TITLE=1`).
`ACR_QUICK_WAIT_MS=6000` shortens the wait; `ACR_QUICK_NO_GHOST=1` skips the Community ghost; `ACR_QUICK_STAGE=N`
fixes the AI fight's stage; `ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=5000` ends the AI fight. Logs say `quick match: ...`.

**Way back.** Remove `quick_match.c` from `ACR_GAME_SOURCES`, the two rows and `NM_QUICK` in `net_menu.{h,c}`,
`arena_quick_ghost`, and every `quick` line in `main.c` (`g_quick_*`, `QUICK_HOST_OPEN`, the `g_quick_go` block,
the `g_rogue_fight == 7` branches, `!g_quick_net` on the hub branch). `net_found.quick` and `lobby_host_id` are
harmless to keep. Old builds ignore quick lobbies' modes (they show as another build anyway).

## Over the internet: mission briefings

No server of ours. NETWORK > HOST ONLINE shows player 1 a
**mission briefing**; player 2 picks JOIN WITH A MISSION BRIEFING and
enters it. The briefing is a connection code (`src/net/acr_brief.h`):

> MISSION BRIEFING: Destroy Cobalt Reach underground fortress squatters.
> Payout 48,000 C. Time 03:40. Wingman Vesper.

- **What's in it:** player 1's internet address and port (32 + 16 bits)
  and a 16-bit check, scrambled, written as 6 words (lists of 64, 64,
  128, 128, 128, 128), payout 1,000-99,000 C, time 00:00-23:59 and a
  wingman (256 names): about 65 bits. The word lists are data
  (`src/net/acr_brief_words.c`): any words, but keep the list sizes, the
  alphabetical order and no word twice (`test_brief` checks).
- **Finding the address:** the link asks public STUN servers (Google,
  Cloudflare, Nextcloud; `ACR_STUN=host:port` overrides) what address its
  socket shows to the internet. The same PC and port give the same
  briefing every time.
- **Step 1, one code:** player 2 sends straight to player 1's address. If
  player 1's router lets it in (many do; always when UDP port 7777 is
  forwarded), the match starts.
- **Step 2, the read-back:** after 5 seconds without an answer, player 2's
  screen flashes URGENT MISSION REQUEST, then shows a **READ-BACK** (player
  2's own address, the same kind of code). Player 1 presses A on the
  briefing screen and enters it; player 1 then sends to player 2 five
  times a second ("punching"), which opens player 1's router for player
  2's packets. Player 2 keeps trying for 5 minutes.
- **The router (UPnP):** while the briefing is prepared, the game also asks
  the home router to forward a UDP port to this PC (UPnP, which most home
  routers have on). If it agrees, the briefing carries the router's address
  and that port, so step 1 works even on routers that would otherwise block
  player 2's first packet; the screen says ROUTER: PORT 7777 OPENED FOR THIS
  GAME (UPNP), and the DIRECT IP line shows the same address. If another PC
  already has 7777, a different outside port is used (the briefing carries
  it). The forward is taken away when the session ends, and runs out by
  itself after 2 hours if the game crashes. No UPnP, a router that says no,
  or a router behind another router (its own outside address is private):
  the briefing is built from STUN as before, and the read-back still works.
  Player 2's side asks its router too, which helps its read-back. Takes up
  to about 6 seconds before the briefing shows. `ACR_UPNP=0` turns it off.
  - `src/net/acr_upnp.{h,c}`: the text side (search answers, the router's
    description, SOAP requests and errors), tested in `tests/test_upnp.c`.
  - `src/platform/sdl3/net_upnp.{h,c}`: the talking (SSDP search, HTTP),
    run on a thread by `net_link`; `tests/test_upnp_io.c` runs it against
    a fake router (a taken port, a router that only takes permanent
    forwards, one that refuses, none at all). `ACR_UPNP_SSDP=host:port`
    sends the search to one address instead of the whole network.
- **Entering a code:** each field is a drop-down list (A opens it, up/down
  scrolls, LB/RB or left/right pages, A picks); on a keyboard, typing
  jumps in the list. Either code can always be copied (X on a pad, C or
  Ctrl+C) and pasted (Ctrl+V, or the PASTE row for pads). A typo fails the
  check ("code not recognised"); a read-back entered where a briefing
  belongs is spotted and named.
- **What still can't connect:** two routers that both change the port for
  every destination (some mobile and carrier-grade NAT), unless player 1's
  router opened a port with UPnP. Then: LAN, or
  direct IP with port 7777 forwarded (player 1's screen shows the address),
  or later a relay on a player-run server.
- **Testing on one PC:** `--host-online`, `--join-brief "TEXT"`,
  `--readback "TEXT"` (player 1 enters it at once), `--guest-port N`;
  `ACR_NET_STRICT=1` makes player 1 act like a strict router (nothing gets
  in from an address it hasn't sent to), so step 2 can be seen working.
  Both copies log their code ("netplay: MISSION BRIEFING: ...").

Not the AC1Recomp library (recomp-net): its rollback is built for
recompiled games whose state is a whole PlayStation's memory. Our fight
state is small, so a plain rollback is simpler to trust. Internet codes
use plain STUN and hole punching on the match's own socket instead of
libjuice / full ICE: short codes only have room for one address.

## Partner invites

Design (2026-12-02): once two players are connected (split screen, LAN or
online), each has their own full hub on their own save. Either one picks an
Arena opponent, a mission, Rogue Arena or Versus and chooses WAIT FOR
PARTNER (Versus has no GO SOLO: it always waits). The partner gets a
listing pinned at the top of the matching menu and presses READY; both
games start. The fight runs on the picker's progress; each player's result
goes on their own save. B while waiting cancels the invite.

The messages are `src/net/acr_invite.{h,c}` (no sockets, no clock; tested
in `tests/test_invite.c`): OFFER / CANCEL / READY / LAUNCH, first byte
`'I'`, each naming its offer by number so crossing messages (a cancel and a
ready at once, a new pick while the partner readies the old one) never
launch the wrong thing. Between PCs they ride `net_link_msg_send`; in split
screen they go straight to the other player's side.

Status (2026-12-02, branch `mp-lobby-rework`): steps 1-4. A NETWORK connect
sends both PCs to their own hub with the link kept open. MULTIPLAYER while
linked: the partner's pinned offer at the top (while one is open: `> VERSUS
[READY]` readies a versus; `> PARTNER: ARENA` / `MISSION` opens that menu),
SPLIT SCREEN (crossed out), VERSUS, DISCONNECT. Other menu messages on the link: `'B'` a
player's build (parts, option mask, paint), `'F'` the picker's whole fight
(main.c `hub_coop_setup`), `'Q'` "I left the fight" (the partner goes back
to their hub).

- Step 4: the partner's Arena / mission offer is pinned at the top of
  ARENA (list and ladders) and MISSIONS (folders and list): up from the
  first row, A = READY (`arena_set_pin` / `missions_set_pin`, AC_READY /
  MC_READY). A new offer or a cancel pops a notice on any menu screen for
  4 s (`partner_notice`). The picker waits in a WAITING FOR PARTNER box
  (`partner_wait_draw`), B cancels.
- Versus: VERSUS opens a picker (stage, time limit 2:00 / 3:00 / NONE,
  `vs_pick` in partner_gate.c), OFFER sends it (id = stage, arg = rules)
  and shows the waiting box; the partner's pinned row or VERSUS accepts.
  Stage, rules and seed come from the LAUNCH; each side sends its current
  build (`'B'`) with the offer / ready, so the fight uses today's ACs, not
  those from when the link opened.
- Arena (2v2): both players against two copies of the picker's opponent,
  flown by its own pilot inside the match.
- Missions: co-op as split screen (player 2 behind player 1, the opponent
  as fighter 2). P4 Altered can't be flown online yet (its challenger swap
  runs outside the match).
- Each PC settles its own result on its own save once the end is
  confirmed; the Arena partner climbs only if that foe ranks above them.
  Giving up is a loss; the partner leaving abandons the fight.

### Two hubs

Step 5, first part (2026-12-02): MULTIPLAYER > SPLIT SCREEN gives each player the whole hub in their own
pane (half the window wide, 4:3 or wider, player 1 left), on their own save.

- One player a frame, turn about (`HUB2_SWITCH` at the top of main.c's loop): the waiting player's screen
  state is kept in `hub2[]` (mode, garage, settings pages, save list, partner step...), `p2_swap` puts their
  save in (hangar, builds, missions record, arena ladder), `arena_use_player` / `missions_use_player` their
  place on those screens. The frame then runs as it does for one player.
- Drawing: `acr_render_pane` (acr_render.h) makes the pane the frame's window (`window_size` in main.c
  answers with the pane's size); at the end of the frame the pane's picture is kept (`acr_render_pane_save`)
  and the other player's last one drawn beside it (`acr_render_pane_show`).
- Input: key and button presses wait in their player's line (`hub2[].q`, `split_player_of`); `pads[]` is this
  frame's player's view (their controller as the only one; player 1 alone on the keyboard: none).
  `ACR_KEYS`: `2ok` is taken on player 2's frame only.
- A fight from one hub (AC TEST, a solo Arena fight or mission) takes the whole window; the other player
  waits. Rogue Arena: one player at a time (one run's state).
- Invites (part 2): the same `acr_invite` messages as between PCs, handed straight to the other player's line
  (`HUB_SEND` / `HUB_RECV`, `hub2[].in`; `HUB_ON()` = a linked PC or the other hub). Each player has their own
  invite state (`hub2[].inv`, `mine`, `theirs`). So VERSUS (picker, waiting box), the pinned READY rows and the
  notice work as they do online.
- Fights together are the split screen ones: a launched versus is built on player 1's frame (`hub2_go` ->
  `MODE_TWO_GAP` with `hub2_vs_go`), with the picker's stage and time limit. `MODE_TWO_GAP` is the one frame
  between the hubs and a fight together: presses dropped, nothing shown; the next frame's top puts each
  player back in their hub. Player 1's
  Arena fight / mission: player 2's READY becomes the partner step's "together" (`hub2_together`), then the
  usual split screen co-op. Afterwards each is back on their own screens, each result on their own save.
- Either player can start an Arena fight / mission together (part 3). The fight runs on the picker's frame
  with the picker's save as the main one (`p2_swap` already arranges that), so when player 2 picks, fighter 0
  is player 2's AC and fighter 1 player 1's. `g_split_flip` maps player -> fighter (`player ^ flip`) where the
  fight meets the players: the pads and keyboard (`who`, `ctl[]` is by fighter after the swap; the keyboard
  and each CONTROLS layout stay with their player), the panes (`view = vi ^ flip`: player 1 stays left),
  each player's sound, and leaving (`g_split_left[]` / `g_split_quit_ap[]` are by fighter). Set by the
  partner step's "together" on player 2's frame (`hub2_together` = the picker's side + 1); cleared when the
  fight is over. `ACR_HOLD` (testing) is player 1's controls, so it drives fighter 1 then.
- MULTIPLAYER > SCREENS / SOUND (part 4): player 2's monitor and the fights' sound split (`g_split_out`,
  a `split_out`; reset when a session starts). SCREENS: TWO keeps player 2's window open all session: each hub fills its
  player's window (pane = the whole window; the other window shows its kept picture); player 2's solo fights
  draw there (`g_frame_window`). Both panes / windows are shown from their kept pictures every frame:
  multisampling made the copy softer than the live drawing, and the live side alternates (the "dimmer pane").
- Rogue Arena together (step 6, part 1): ROGUE ARENA > CO-OP (WITH YOUR PARTNER) sends an `ACR_INVITE_ROGUE`
  offer (`RC_COOP_OFFER`, waiting box in rogue.c); the partner's READY is on the listing pinned at the top of
  ARENA. On the launch the picker's frame opens the one-PC co-op screens and keeps the whole window
  (`hub2_rogue`, like a fight together) until the run is left; the picker is the run's player 1
  (`g_split_flip` when player 2 picked). Over a network link: part 2, below.
- MULTIPLAYER > DISCONNECT (either player) ends it: one hub again, player 1's.
- The old shared split hub (one VERSUS / CO-OP box, READY; `MODE_SPLIT`, split_menu.c, `ACR_OLD_SPLIT=1`) is
  gone (2026-12-02): SPLIT SCREEN always opens the two hubs.
- A held direction repeats per player (`g_pad_slot`: `pad_direction` slot 1 / 2 on player 1's / 2's frame).

**All menu screens serve the link** (2026-12-02): ARENA, MISSIONS, Rogue Arena, mail, settings and the save list
used to go straight to `present` after drawing, so the link was only read in the hub. A picker waiting in ARENA
/ MISSIONS never heard READY. They now pass through the invite code first (`MENU_PRESENT` -> `hub_link:`).

Testing aids: `ACR_HUB_LOG=1` logs each invite message and hub command; `ACR_FAST_CARD=1` stops slow frames
from holding the loading card (software GL).

Step 6, part 2 (done): Rogue Arena co-op from the hubs over a network link. The LAUNCH of an
`ACR_INVITE_ROGUE` starts the run's online session on both PCs (`rogue_coop_hub_begin`): the picker keeps the
run and is its player 1 whichever side of the link they are (`net_info.local` is the run's player during a
fight and `hub_link_side` again after). Either player leaving sends `'Z'`; both return to their hubs and the
link stays (`hub_rogue_net`, `rogue_net_over`). While the session is on, rogue_tick reads the link's menu
messages and the hub's loop stays out. All six steps of the rework are done.

## Next

- Co-op: the Arena's rankers as the AI ACs once the Arena work lands; a
  friendly-fire switch if wanted.
- Online: clickable `acr://` links for codes (UPnP port opening done,
  2026-11-25); NAT-PMP / PCP for routers that have those instead of UPnP.
- Lockstep mode for LAN, spectators, more players (host-run model), Xbox
  System Link.
- Replays: the pads of a match are all it takes (REC on the HUD).

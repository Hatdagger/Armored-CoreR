# Spectating a big online match

In a big online match (NETWORK > BIG MATCH, docs/BIG-MATCHES.md), a player whose AC is knocked out
no longer sits on their wreck until the round ends. About 2.5 seconds after going down, their screen
becomes a spectator view of the pilots still fighting, using the replay viewer's cameras
(docs/REPLAYS.md).

## What you see and press

- Top line: `SPECTATING  <PILOT>  AP <n>  <CAMERA>`. The fight's own HUD is hidden.
- D-pad left / right (keyboard Z / C or the arrow keys): the previous / next pilot. Only ACs still up
  are in the list; it starts on a teammate when one is left. If the pilot you watch goes down, the
  view moves to the next one by itself.
- X: the camera. CHASE (over the pilot's shoulder, first), ORBIT, TV (set-down cameras that cut),
  FREE (sticks / WASD + IJKL fly it).
- Back (keyboard H): hide the words.
- Esc and everything else work as before (Esc leaves the match).
- When the round ends the spectator view closes and the usual result shows. A new round starts you
  in your own AC again.

The connection warnings (HOST LEFT, CONNECTION LOST, WAITING FOR THE HOST) still show over it.

## Why it cannot put the match out of step

It is a camera only. `fight_cam.c` picks which fighter the picture follows and where the eye is;
it never writes to the battle, sends nothing, and your pad's packets go to the host as before
(a downed AC ignores them). The host-run checks (`CHECKS` on the status line) are untouched.

## Where

- `src/platform/sdl3/fight_cam.{h,c}`: `fcam_spectate_open / _on / _close / _alive`, the `C.spec`
  state beside the replay and photo ones.
- `src/platform/sdl3/main.c`: the block headed "Spectating (docs/SPECTATING.md)" just before the
  replay viewer's frame block opens and closes it; `cam_` follows `fcam_follow()`.

## Not done

- Lobby guests joining only to watch (a seat with no AC). The big match link gives every seat an
  AC; a watch-only seat needs a new `net_party` version and host-run support.
- The 2-player hub link (1v1 / 2-player co-op rollback): a knock-out there ends the round.
- Ally name tags and photo mode while spectating.

## Testing aids

- `ACR_SPECTATE=1`: this copy spectates from the start of the round (its own AC stays up and
  stands still). `ACR_SPEC_CAM=0..3` picks the camera, `ACR_SPEC_NEXT_MS=ms` moves to the next
  pilot that often. Log lines start `spectate:`.
- `ACR_NO_SPECTATE=1`: off (the old view from your wreck).
- Two copies: `--party-host --party-acs 4` with `ACR_PARTY_START=2`, and
  `--party-join 127.0.0.1 --guest-port 7791` (see docs/BIG-MATCHES.md "Testing").

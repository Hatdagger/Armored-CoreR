# Keyboard and mouse

Asked by the owner on 2026-12-07 ("lets add keyboard and mouse controls so I can test on pc"), with the layout:
WASD to move, mouse to look, Space to boost, click for weapons, wheel or Tab to swap weapons.

The keyboard already flew every fight action (and could be remapped). This adds the mouse and moves the standard
keys to WASD.

## Standard layout (player 1)

| Action | Keys | Mouse |
| --- | --- | --- |
| Walk forward / back | W / S (arrow up / down) | |
| Strafe left / right | A / D | |
| Turn | Q / E (arrow left / right) | move left / right (MOUSE AIM) |
| Tilt the view | Page Up / Page Down (both: level) | move forward / back (MOUSE AIM) |
| Boost (with a direction) / rise (alone) | Space | |
| Fire | F | left click |
| Switch weapon | Tab | wheel (either way) |
| Blade | V | right click |
| Switch target | X | middle click |
| Pause (frees the mouse) | Esc | |

Menus are unchanged: arrow keys / WASD, Enter, Esc.

## The CONTROLS page

SYSTEM > SETTINGS > CONTROLS, **KEYS+MOUSE** tab (left / right switches tabs).

- An action row, then any key: the key. Any mouse button (or the wheel) instead: the row's mouse button. Delete:
  the row has no mouse button. A key or button already used elsewhere swaps. The wheel can't be held, so only
  SWITCH WEAPON, BLADE and SWITCH TARGET take it.
- **MOUSE AIM** ON / OFF (ON as standard). Off: the mouse only clicks and the pointer stays free.
- **MOUSE SPEED** 1-10 (5 as standard), A steps it round.
- **MOUSE Y** NORMAL (mouse forward tilts the view up) / INVERTED.
- STANDARD LAYOUT puts the keys and mouse buttons back (not the three mouse settings).
- Saved in `controls.toml`: `key_layout = 2`, `mouse_<action> = 0-6` (0 none, 1 left, 2 middle, 3 right, 4 / 5 the
  side buttons, 6 the wheel), `mouse_aim`, `mouse_speed`, `mouse_invert_y`.
- A `controls.toml` from before (no `key_layout`) whose turn and strafe keys were the old standard (A / D turn,
  Q / E strafe) moves to the new one on load; one changed by hand keeps its keys.

## How the mouse aims (fairness)

The mouse is the right stick of Dual Analog (docs/DUAL-ANALOG.md): its movement becomes the same `stick_rx` /
`stick_ry` bytes, so **it can never turn faster than the AC's legs or tilt faster than AC1's look speed**. It
gives finer aim, not a faster one, and pilots on a pad meet it on equal terms.

- Each mouse count is worth some time of full-speed turning (`MOUSE_AIM_COUNT_S` x speed; `mouse_aim.h`). Each
  frame takes at most one frame of it out; how much of the frame it fills is the push. A slow move turns slowly, a
  quick flick turns at full speed and finishes over the next frames, but never more than a quarter second
  (`MOUSE_AIM_STORE_S`) after the hand stops.
- The turn push is shaped (127 x a^(2/3)) to undo the sim's input^1.5 turn curve, so the turn's speed follows the
  mouse's speed. The tilt is linear.
- A key, the d-pad or a stick already turning (or tilting) wins over the mouse that frame.
- The pointer is held in the window (SDL relative mode) only while player 1 is flying: paused, the result screen,
  menus and a window without focus give it back. Not on Android (touch is reported as a mouse there).
- SP-MODERN pilots (shelved) get no mouse aim.

## Replays, netplay, the sim

Nothing in the sim, the rollback pad or the replays changed: the mouse fills fields Dual Analog already sends
(rollback version 3), so replays play back and online matches stay in step. Xbox and Android builds don't use
the mouse code.

## Code

`src/platform/sdl3/mouse_aim.c/.h` (counts to pushes, no SDL; `tests/test_mouse_aim.c`), `controls.c` (mouse
buttons, settings, the page rows, `controls_mouse_event` / `_grab` / `_take`), `main.c` (`mouse_apply` in
`read_input`; `g_mouse_frame` and the grab at the top of the event loop).

## Not checked yet

- On a real Windows PC with a real mouse (the container has none): the feel of MOUSE SPEED 5, the flick spread,
  and the pointer being held and given back.

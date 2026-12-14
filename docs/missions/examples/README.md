# Sample missions

Missions made with the ACR Mission Builder, as templates. The builder packs this folder as `mission-examples/`
next to itself and copies each file into MY MISSIONS the first time it starts (once: a sample you delete stays
deleted; the names copied are kept in `builder-examples.txt` in the game's folder). Click **OPEN** in the builder
until it shows, or fly it in the game under MISSION SELECT > MY MISSIONS. Like every mission file, it holds no
disc data: it needs Master of Arena in your import (map 2 and units from maps 0-3).

## SAMPLE PLANT LOCKDOWN (`sample-plant-lockdown.toml`, 2026-12-10)

![The sample in the builder](sample-plant-lockdown.png)

Owner: "Can you give me a sample map using the builder so I have a template for reference?". Map 2 (Master of
Arena's "Destroy Berserk" plant): the start hall, the upper hall, and the two side bays behind doors.

| Builder step | What it shows | In the file |
| --- | --- | --- |
| UNIT: 2 Berserk MTs, a glider drone MT in the start hall | plain enemies | `unit` lines 50-52 |
| UNIT + IS PROTECT: the transport carrier by your start | lose it and the mission fails | `allies`, `defend` = 53 |
| UNIT + IS ALLY: an armoured car | fights on your side | `allies` = 54 |
| UNIT + IS TARGET: the cruiser deck cannon in the west bay | the win is "destroy the targets" | `targets` = 55, `win` |
| UNIT + IS ON TRIG 1: 2 Berserk MTs in the upper hall | held back until trigger 1 | `later` 56, 57 |
| UNIT + IS ON TRIG 4: 2 glider drone MTs at the hall's east side | held back until trigger 4 | `later` 58, 59 |
| AREA: one box round the halls and bays | your own play area in place of the map's | `perimeter` |
| TRIG: a box over the upper hall, THEN BRING IN | T1: the ambush as you walk in | `trigger = ["area", ...]` |
| DOOR: click the west bay door, then the ground in the east bay | LOCK 1 and KEY 1; the builder adds T2 (key picked up, open the doors) | `lock`, `key`, T2 |
| TRIG + OTHER KIND: TIME 3 s, SAY | T3: the radio tells you the plan | `trigger = ["time", ...]` |
| TRIG: KEY PICKED UP, BRING IN | T4: taking the key wakes the drones | `trigger = ["key", ...]` |
| TRIG: AFTER T1 2 s, SAY / AFTER T4 1 s, SAY | T5, T6: radio lines after the ambushes | `trigger = ["after", ...]` |
| NAME, BRIEFING, SAVE | page 1 is your text, page 2 the summary | `name`, `pages` |

The bays are a level under the halls' roofs: the builder shows the start's level (cut under the hall roof), so to
put something in a bay, lower the view cut with `,` until the bay floor shows, place it, then `.` to go back.

Checked headless 2026-12-10: the game read it ("11 events"), all 10 units on a floor; at the start the T3 line;
walking into the west bay door: "Locked. Find the key."; starting at the key: "Key picked up.", "Door unlocked.",
"They saw you take the key. Drone MTs moving in!".

Made by this builder script (HUD clicks with the view at `look 0 -7000`, `zoom 0.45`, 1280x720), for remaking it
after a builder change:

```
map 2;look 0 -7000;zoom 0.45;unit 2:1;click 253 267;unit 2:1;click 360 267;unit 0:2;click 307 300;
unit 3:1;click 280 333;role 2;unit 0:1;click 335 345;role 1;tool trig;drag 262 140 356 205;trig do 1;
cut -2200;tool unit;unit 1:2;click 157 187;role 3;tool door;lock 66;click 450 200;cut 2200;tool unit;
unit 2:1;click 247 153;role 8;unit 2:1;click 373 153;role 8;unit 0:2;click 420 300;role 11;unit 0:2;click 440 330;role 11;
tool area;drag 134 79 483 388;trig new;trig when 1;trig secs 3;trig text Raven, the reactor control ...;
trig new;trig when 5;trig key 1;trig do 1;trig new;trig when 3;trig after 1;trig secs 2;trig text Ambush ...;
trig new;trig when 3;trig after 4;trig secs 1;trig text They saw you take the key. Drone MTs moving in!;
name SAMPLE PLANT LOCKDOWN;brief ...;save
```

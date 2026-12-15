# ACR ARENA

Armored-CoreR's own ranked arena (owner, 2026-12-15): **49 original ACs in seven classes of seven**. Every class
fights on one stage, and its ACs are built and flown for that stage. Squads share a frame, paint and emblem; solo
pilots each have their own paint and emblem. Every AC has a profile, and the lore ties them together: siblings
across classes, rivals, mentors and debts.

## How it plays

- **Where:** hub ARENA > ACR ARENA (second row, under COMMUNITY), or the arena list's last row.
- **Ladder:** the player starts at rank 50 and climbs. Like PP ARENA, only the rank just above can be challenged;
  beaten ACs below can be rematched for fun (no money). The first win over an AC pays its prize money. No prize
  parts. Open from the start.
- **Stage:** the challenge window offers only the AC's class stage (1 / 1). Classes from bottom to top:
  G Dark Warehouse, F Scaffold Yard, E Snow Bunkers, D Night City, C Ocean Platform, B Pillar Hall, A Lunar Base.
  All seven are Master of Arena stages, so an MoA import alone is enough.
- **Pilots:** the hard (utility) AI with each AC's own sliders and skill (30 at rank 49 up to 100 at the top).
  Class A pilots carry Human PLUS (levels 2-6). Prize money runs from 1,600 C (rank 49) to 300,000 C (rank 1).
- **Emblems:** drawn by the game, not read from a disc: a round badge in the AC's colours with an 8 x 8 picture
  (`emblem.c`, `k_acr_shape`). Beaten ACs' emblems show up in EMBLEM's won list like any arena opponent's.
- **Legality:** every build passes the VS START check on Master of Arena's parts (weight, energy, arm load,
  option slots, caterpillar and weapon-arm rules). `tools/arena/acr_arena_check.py` checks the file against an
  import's `parts/` folder; the game checks again on load and keeps any AC that fails (or names a part the import
  doesn't have) out of the list, so the ladder still has its 50 places.

## Files

- `data/arena/acr-arena.txt`: the roster (format at its top). Built into the game (`acr_arena_data.c`, CMake).
  The file order is the ladder: the first AC is rank 1.
- `src/gen1/acr_gen1_arena.{h,c}`: arena number 11 `ACR_GEN1_ARENA_ACR` (`ACR_GEN1_ARENA_COUNT` 12), named
  "ACR ARENA", always open.
- `src/platform/sdl3/arena.c`: "ACR ARENA" block (`acr_add_foes` reads the roster, `acr_stage_of`,
  `acr_hide_absent`), list row `ROW_ACR` (= `ARENA_ROW_ACR` 13), the class stage in `ask_stages` and
  `prepare_fight`, the class name on the VS screen. The Community Arena's internal number moved from 11 to 12
  (it is `ACR_GEN1_ARENA_COUNT`; never saved).
- `src/platform/sdl3/emblem.c`: `a:11:R` emblems drawn from the roster's `emblem` line.
- `src/platform/sdl3/garage.c`: hub entry `M_AR_ACR`.

## Way back

Revert the PR. Saves keep working: an `arena.toml` written with ACR ARENA has a ladder with `number = 11` that an
older build skips (it only reads arenas below its count). Editing the roster alone (names, builds, order) needs no code:
a changed number of ACs resets just this ladder (`acr_gen1_arena_sync`).

## The roster

### Class A: The Crown (Lunar Base, stage 20)

Lunar base. the seven who hold the city's top ranks. low gravity, long falls, nowhere to hide: only complete pilots last here.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 1 | Solace | Terminus | solo | HD-X1487 / XCL-01 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/4 / WC-LN350 / LS-99-MOONLIGHT / WG-XP2000 | 300,000 |
| 2 | Maren Voss | Widow'S Lantern | solo | HD-D-9066 / XXA-S0 / AN-25 / LN-502 / GBG-10000 / RATOR / B-HP25 / WC-01QL / WM-MVG404 / LS-1000W / WG-RF/P | 240,000 |
| 3 | Osric Hale | Cathedral | solo | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WR-M70 / LS-3303 / WG-B2180 | 210,000 |
| 4 | Rho Vante | Parallax Rho | Parallax | HD-ZERO / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WM-S60/4 / WM-S60/4 / LS-200G / WG-HG512 | 180,000 |
| 5 | Tau Vante | Parallax Tau | Parallax | HD-ZERO / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WR-S50 / WR-S50 / LS-1000W / WG-HG512 | 170,000 |
| 6 | Ignatz Brunner | Orbital Debt | solo | HD-H10 / XCH-01 / ANKS-1A46J / LNKS-1B46J / GBX-XL / TRYX-QUAD / B-P351 / - / - / LS-3303 / WG-XC4 | 150,000 |
| 7 | Nikola Seraph | Halo Meridian | solo | HD-REDEYE / XXA-S0 / AN-K1 / LN-SSVT / GBG-10000 / FBMB-18X / B-T001 / WC-XP4000 / RXA-77 / LS-99-MOONLIGHT / WG-XP1000 | 130,000 |

### Class B: Pillar Saints (Pillar Hall, stage 22)

Pillar hall. a duelling hall of stone columns. missiles curl around cover, blades wait behind it. every pilot here fights from pillar to pillar.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 8 | Abbess Corvina | Vespers | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / XCS-9900 / - / LS-3303 / WG-RF35 | 110,000 |
| 9 | Brother Anselm | Matins | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WM-S60/6 / LS-3303 / WG-RF35 | 95,000 |
| 10 | Sister Perpetua | Compline | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WM-S40/2 / RXA-77 / LS-99-MOONLIGHT / WG-HG770 | 90,000 |
| 11 | Desmond Quill | Palimpsest | solo | HD-12-RADAR / XXL-D0 / AN-K1 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WC-GN230 / - / LS-200G / WG-RFM118 | 80,000 |
| 12 | Hanna Lind | Penitent | solo | HD-ONE / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / QX-21 / B-P320 / WM-MVG802 / WC-CN35 / LS-200G / WG-MG500/E | 72,000 |
| 13 | Viktor Arne | Colonnade | solo | HD-X1487 / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WM-L201 / WM-L201 / LS-3303 / WG-B2120 | 66,000 |
| 14 | Lucia Espada | Tolling Bell | solo | HD-HELM / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / TRYX-BOXER / B-T001 / WR-S50 / WR-S50 / LS-1000W / WG-HG235 | 60,000 |

### Class C: Halcyon Tide (Ocean Platform, stage 39)

Ocean platform. a steel deck over open sea. fall in and the match is over. every ac here is light, flies well and fights with energy guns above the waves.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 15 | Capt. Isolde Ray | Halcyon | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WC-XP4000 / WM-S40/1 / LS-1000W / WG-XP2000 | 58,000 |
| 16 | Odell Ray | Shearwater | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WM-S40/2 / WM-S40/2 / LS-2001 / WG-XP1000 | 52,000 |
| 17 | Meri Kalani | Petrel | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WC-01QL / - / LS-1000W / WG-HG770 | 48,000 |
| 18 | Gull | Gale Warning | solo | HD-01-SRVT / XXA-S0 / AN-K1 / LN-501 / GBG-10000 / QX-AF / B-T001 / WM-S40/1 / WM-S40/1 / LS-2001 / WG-XP1000 | 44,000 |
| 19 | Sandor Peak | Undertow | solo | HD-2002 / XCA-00 / AN-201 / LB-1000-P / GBG-XR / TRYX-BOXER / B-T001 / WC-LN350 / - / LS-200G / WG-RF/5 | 40,000 |
| 20 | Rosa Fletcher | Kingfisher | solo | HD-4004 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-XW11 | 36,000 |
| 21 | Tobias Wren | Sea Glass | solo | HD-HELM / XCL-01 / AN-K1 / LN-SSVT / GBG-10000 / QX-9009 / B-T001 / WC-XP4000 / - / LS-2001 / WG-XP2000 | 32,000 |

### Class D: Neon Wolves (Night City, stage 36)

Night city. towers, neon and dark streets. these acs hunt from rooftops, use radar to see round corners and strike from the blind side of a block.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 22 | Kaito Renji | Akainu | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WM-S60/4 / RXA-77 / LS-1000W / WG-RF35 | 30,000 |
| 23 | Suzu Renji | Shiroinu | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WC-LN350 / RXA-77 / LS-1000W / WG-RF/5 | 27,000 |
| 24 | Jax Morrow | Bloodhound | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WR-M50 / RXA-77 / LS-200G / WG-MG500 | 24,000 |
| 25 | Madame Okonkwo | Proxy Vote | solo | HD-06-RADAR / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / COMDEX-G8 / B-P320 / WM-MVG802 / WM-MVG404 / LS-2001 / WG-HG512 | 22,000 |
| 26 | Pip Lowe | Alley Cat | solo | HD-4004 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-HG770 | 20,000 |
| 27 | Deacon Holt | Streetlight | solo | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WC-CN35 / WC-CN35 / LS-3303 / WG-MG500 | 18,000 |
| 28 | Lumen | After Hours | solo | HD-D-9066 / XXA-S0 / AN-K1 / LN-501 / GBG-10000 / RATOR / B-T001 / WC-01QL / RXA-77 / LS-2001 / WG-XP1000 | 16,000 |

### Class E: Permafrost Battery (Snow Bunkers, stage 32)

Snow bunkers. frozen trenches and concrete bunkers. these acs dig in, hide behind the walls and shell you with heavy guns, grenades and artillery.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 29 | Gen. Arkady Volk | Winter Line | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-GN230 / WM-L201 / - / WG-B2120 | 15,000 |
| 30 | Sgt. Nadia Volk | Hoarfrost | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WR-L24 / WM-S60/6 / - / WG-RFM118 | 13,500 |
| 31 | Pvt. Emil Dorn | Ice Pick | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-CN35 / WC-CN35 / - / WG-MG500 | 12,000 |
| 32 | Mother Hubbard | Larder | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-MOS4545 / GBX-XL / TRYX-QUAD / - / WM-X10 / WC-GN230 / - / WG-PB26 | 11,000 |
| 33 | Ulf Bjorn | Avalanche | solo | HD-G780 / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WR-L24 / WR-L24 / LS-3303 / WG-B2120 | 10,000 |
| 34 | Yeva Strom | Whiteout | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WC-SPGUN / - / LS-200G / WG-RF/5 | 9,000 |
| 35 | Old Gruber | Dugout | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-UKI60 / GBX-TL / QX-9009 / - / WC-XC8000 / - / - / WG-RFM118 | 8,000 |

### Class F: Kestrel Wing (Scaffold Yard, stage 24)

Scaffold yard. a building site of steel frames and platforms. these acs jump, perch and drop: the high ground wins here, and they always know where it is.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 36 | Wren Ashford | Kestrel One | Kestrel Wing | HD-ONE / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WM-S60/4 / - / LS-1000W / WG-RF35 | 7,500 |
| 37 | Cole Ashford | Kestrel Two | Kestrel Wing | HD-ONE / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WR-M50 / - / LS-1000W / WG-MG500 | 7,000 |
| 38 | Rivet | Hard Hat | solo | HD-H10 / XCH-01 / AN-3001 / LN-S3 / GBG-10000 / QX-9009 / B-P320 / WM-S60/6 / WR-S50 / LS-3303 / WG-RFM118 | 6,500 |
| 39 | Amira Desai | Crane Dancer | solo | HD-4004 / XXA-S0 / AN-25 / LN-501 / GBG-10000 / QX-AF / B-HP25 / WM-S40/2 / - / LS-1000W / WG-HG512 | 6,000 |
| 40 | The Surveyor | Plumb Line | solo | HD-08-DISH / XCA-00 / AN-K1 / LB-4400 / GBG-XR / QX-9009 / B-P350 / WC-LN350 / - / LS-2001 / WG-RF/P | 5,500 |
| 41 | Dolly Marsh | Wrecking Ball | solo | HD-G780 / XCH-01 / AN-D-7001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WM-X5-AA / WC-ST120 / LS-3303 / WG-B2120 | 5,000 |
| 42 | Sparrow | First Perch | solo | HD-01-SRVT / XCA-00 / AN-201 / LB-1000-P / GBG-XR / TRYX-BOXER / B-T001 / WM-S40/1 / - / LS-2001 / WG-RF35 | 4,500 |

### Class G: Lamplight Wreckers (Dark Warehouse, stage 26)

Dark warehouse. low roof, dark corners, no room to fly. every ac here fights up close with blades, flames, shotguns and raw armour. the entry class.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Prize |
|---|---|---|---|---|---|
| 43 | Magda Krupp | Furnace | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-21 / B-P320 / WC-ST120 / WC-ST120 / LS-3303 / WG-FG99 | 4,000 |
| 44 | Otto Krupp | Bellows | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-21 / B-P320 / WC-SPGUN / WM-X5-AA / LS-3303 / WG-FGI-00 | 3,600 |
| 45 | Tiny | Forklift | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-21 / - / WC-CN35 / WC-CN35 / - / WG-MG500 | 3,200 |
| 46 | Nell Vance | Moth | solo | HD-4004 / XXA-S0 / AN-25 / LN-1001-PX-0 / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-HG770 | 2,800 |
| 47 | Bruno Salt | Knuckles | solo | HD-GRY-NX / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / QX-21 / B-P320 / WC-SPGUN / - / LS-99-MOONLIGHT / WG-HG512 | 2,400 |
| 48 | Patch | Stowaway | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-P350 / WC-ST120 / - / LS-200G / WG-AR1000 | 2,000 |
| 49 | Lamp | Night Watch | solo | HD-06-RADAR / XCA-00 / AN-101 / LN-1001 / GBG-XR / COMDEX-G0 / B-P320 / WM-S40/1 / RXA-77 / LS-2001 / WG-RF35 | 1,600 |


# ACR ARENA and ACR DEEP LEAGUE

Armored-CoreR's own ranked arenas (owner, 2026-12-15; doubled the same day: "double it and make it better"):
**98 original ACs in two leagues of seven classes of seven**. Every class fights on one stage, and its ACs are built
and flown for that stage. Squads share a frame, paint and emblem; solo pilots each have their own. Every AC has a
profile and a ties line, and the ties run across both leagues: siblings, mentors, debts, rivals and old wars.

## The world

- **Calder City** runs two leagues. **ACR ARENA** is the public one: broadcast to every bar in the city, safety
  rules on. **ACR DEEP LEAGUE** is the one nobody may film: no rules, bigger purses, seven venues the public league
  won't touch.
- **The Architect** designed the floors, wrote the ranking rules and built both leagues with corporate money. He
  holds the Deep League's top (KEYSTONE, the only KARASAWA in the city). He taught **Solace** (TERMINUS, the public
  league's #1) to fly; Solace left the Deep League to get away from him.
- The **Lazarus Unit** in the Chrome Test Lab brings back pilots who should not have survived. Subject 7 is a Crown
  duellist the public league buried; Halo Meridian took her seat.
- Families and debts cross the leagues: Maren Voss stays at #2 to pay her brother Emery's debts to the Architect;
  the Nolan Gang, the Mirage Cartel and the Neon Wolves trade, marry and steal from each other; the Krupps learned
  their trade on Bea Hollis's shift in the Dark Cavern; Old Brine taught Sandor Peak to dive.

## How it plays

- **Where:** hub ARENA > ACR ARENA and DEEP LEAGUE (rows 2 and 3, under COMMUNITY), or the arena list's last rows.
  Both are open from the start.
- **Ladders:** the player starts at rank 50 of each and climbs. Like PP ARENA, only the rank just above can be
  challenged; beaten ACs below can be rematched for fun (no money). The first win over an AC pays its prize. No
  prize parts. ACR ARENA pays 1,600 C (rank 49) to 300,000 C (rank 1); the Deep League 7,000 C to 750,000 C.
- **Stage:** the challenge window offers only the AC's class stage. ACR ARENA, bottom to top: Dark Warehouse,
  Scaffold Yard, Snow Bunkers, Night City, Ocean Platform, Pillar Hall, Lunar Base. Deep League: Seabed, Green Silo,
  Garden Plaza, Red Dusk Town, Dark Cavern, Sundown Desert, Chrome Test Lab. The last three are Project Phantasma
  stages: with only Master of Arena imported their classes fight on Dark Warehouse, Red Dusk Town and Pillar Hall.
- **Pilots:** the hard (utility) AI with each AC's own sliders and skill: ACR ARENA 30 to 100, Deep League 50 to
  100. Top classes carry Human PLUS (the Architect level 9).
- **Profiles:** name, AC, class and team on the left; the text box turns its page every 6 s (the owner's 4-line box
  stays), the last page being the AC's ties, with "1/3" in its corner. Long names step down a size instead of
  being cut.
- **Emblems:** drawn by the game (`emblem.c`, `acr_emblem_64`): a frame (circle, shield, diamond, hex, square) in
  the picture's colour, a patterned field (plain, split, quarter, stripe, ring, chevron), and an 8 x 8 picture
  smoothed to 16 x 16 with Scale2x and outlined in dark. 68 pictures (`k_acr_shape`). Beaten ACs' emblems show up
  in EMBLEM's won list like any arena opponent's. Preview: project file `acr-arena/emblems.png`.
- **Wingmen:** every AC of both leagues can be hired to fly beside you in our missions (docs/WINGMEN.md).
- **Legality:** every build passes the VS START check on Master of Arena's parts (weight, energy, arm load, option
  slots, caterpillar, weapon-arm, heavy-hand and two-slot rules). `tools/arena/acr_arena_check.py` checks the file
  (builds, name and text lengths, emblem specs, at most 49 per league) against an import's `parts/` folder; the
  game checks again on load and keeps any AC that fails (or names a part the import doesn't have) out of the list,
  so the ladder keeps its 50 places.
- **Seasons (2026-12-17):** both leagues start again every month (UTC), with season prizes, titles and emblems for
  your best rank: docs/SEASONS.md.

## Files

- `data/arena/acr-arena.txt`: the roster (format at its top), both leagues. Built into the game (`acr_arena_data.c`,
  CMake). The file order is the ladder: a league's first AC is its rank 1.
- `src/gen1/acr_gen1_arena.{h,c}`: arenas 11 `ACR_GEN1_ARENA_ACR` and 12 `ACR_GEN1_ARENA_ACR2`
  (`ACR_GEN1_ARENA_COUNT` 13), always open.
- `src/platform/sdl3/arena.c`: the "ACR ARENA and ACR DEEP LEAGUE" block (`acr_league`, `acr_add_foes`,
  `acr_stage_of` with the stand-in stage, `acr_hide_absent`), list rows `ROW_ACR` / `ROW_ACR2` (13, 14), the class
  stage in `ask_stages` and `prepare_fight`, the class on the VS screen, the profile (`draw_acr_pages`). The
  Community Arena's internal number is `ACR_GEN1_ARENA_COUNT` (now 13; never saved).
- `src/platform/sdl3/emblem.c`: `a:11:R` / `a:12:R` emblems drawn from the roster's `emblem` line.
- `src/platform/sdl3/garage.c`: hub entries `M_AR_ACR`, `M_AR_ACR2`.

## Way back

Revert the PRs (429 first league; the doubling PR after it). Saves keep working: an `arena.toml` with these ladders
(`number = 11`, `12`) loads in an older build, which skips arenas past its count. Editing the roster alone (names,
builds, order) needs no code: a changed number of ACs resets just that ladder (`acr_gen1_arena_sync`).

## The roster

### ACR ARENA

Calder city's public league: broadcast to every bar in the city, safety rules on.

#### Class A: The Crown (Lunar Base)

Lunar base. the seven who hold the city's top ranks. low gravity, long falls, nowhere to hide: only complete pilots last here.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 1 | Solace | Terminus | solo | HD-X1487 / XCL-01 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/4 / WC-LN350 / LS-99-MOONLIGHT / WG-XP2000 | 100 +HP6 | 300,000 | Taught to fly by the architect in the deep league, and left it. picked halo meridian for the crown. |
| 2 | Maren Voss | Widow'S Lantern | solo | HD-D-9066 / XXA-S0 / AN-25 / LN-502 / GBG-10000 / RATOR / B-HP25 / WC-01QL / WM-MVG404 / LS-1000W / WG-RF/P | 98 +HP5 | 240,000 | Sister of emery voss (glass cannon). pays his debts to the architect, which is why she stays at number two. |
| 3 | Osric Hale | Cathedral | solo | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WR-M70 / LS-3303 / WG-B2180 | 95 +HP4 | 210,000 | Solace's oldest rival. colonnade's pilot was his bodyguard in the corporate years. |
| 4 | Rho Vante | Parallax Rho | Parallax | HD-ZERO / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WM-S60/4 / WM-S60/4 / LS-200G / WG-HG512 | 94 +HP3 | 180,000 | Twin brother of tau vante. they have never fought each other and never will. |
| 5 | Tau Vante | Parallax Tau | Parallax | HD-ZERO / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WR-S50 / WR-S50 / LS-1000W / WG-HG512 | 94 +HP3 | 170,000 | Twin sister of rho vante. trained by lucia espada on the southern circuit. |
| 6 | Ignatz Brunner | Orbital Debt | solo | HD-H10 / XCH-01 / ANKS-1A46J / LNKS-1B46J / GBX-XL / TRYX-QUAD / B-P351 / - / - / LS-3303 / WG-XC4 | 92 +HP2 | 150,000 | Holds the markers of half the public league. pip lowe and the neon wolves both pay him. |
| 7 | Nikola Seraph | Halo Meridian | solo | HD-REDEYE / XXA-S0 / AN-K1 / LN-SSVT / GBG-10000 / FBMB-18X / B-T001 / WC-XP4000 / RXA-77 / LS-99-MOONLIGHT / WG-XP1000 | 92 +HP2 | 130,000 | Took the crown seat of a duellist who died at lunar base. the deep league says she did not stay dead. |

#### Class B: Pillar Saints (Pillar Hall)

Pillar hall. a duelling hall of stone columns. missiles curl around cover, blades wait behind it. every pilot here fights from pillar to pillar.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 8 | Abbess Corvina | Vespers | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / XCS-9900 / - / LS-3303 / WG-RF35 | 90 +HP1 | 110,000 | Trained by padre tomas of red dusk town. former mentor of hanna lind. |
| 9 | Brother Anselm | Matins | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WM-S60/6 / LS-3303 / WG-RF35 | 88 | 95,000 | The saints' oldest member. turned mattias varga down, politely, three times. |
| 10 | Sister Perpetua | Compline | Pillar Saints | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WM-S40/2 / RXA-77 / LS-99-MOONLIGHT / WG-HG770 | 88 | 90,000 | Lucia espada's sparring partner. neither has won more than the other. |
| 11 | Desmond Quill | Palimpsest | solo | HD-12-RADAR / XXL-D0 / AN-K1 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WC-GN230 / - / LS-200G / WG-RFM118 | 86 | 80,000 | Wrote the only book about the deep league. the architect bought every copy. |
| 12 | Hanna Lind | Penitent | solo | HD-ONE / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / QX-21 / B-P320 / WM-MVG802 / WC-CN35 / LS-200G / WG-MG500/E | 85 | 72,000 | Left the pillar saints after a fight with abbess corvina. neither will say what about. |
| 13 | Viktor Arne | Colonnade | solo | HD-X1487 / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WM-L201 / WM-L201 / LS-3303 / WG-B2120 | 84 | 66,000 | Osric hale's old bodyguard. drew an arm-wrestle with oskar the strong. |
| 14 | Lucia Espada | Tolling Bell | solo | HD-HELM / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / TRYX-BOXER / B-T001 / WR-S50 / WR-S50 / LS-1000W / WG-HG235 | 84 | 60,000 | Trained the parallax twins. spars with sister perpetua. |

#### Class C: Halcyon Tide (Ocean Platform)

Ocean platform. a steel deck over open sea. fall in and the match is over. every ac here is light, flies well and fights with energy guns above the waves.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 15 | Capt. Isolde Ray | Halcyon | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WC-XP4000 / WM-S40/1 / LS-1000W / WG-XP2000 | 86 | 58,000 | Sister of odell ray. fired finn marlowe. the drowned choir sang at her wedding. |
| 16 | Odell Ray | Shearwater | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WM-S40/2 / WM-S40/2 / LS-2001 / WG-XP1000 | 84 | 52,000 | Brother of isolde ray. writes to novice mira of the drowned choir. |
| 17 | Meri Kalani | Petrel | Halcyon Tide | HD-D-9066 / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / RATOR / B-HP25 / WC-01QL / - / LS-1000W / WG-HG770 | 83 | 48,000 | Threw doc halloran off the platform for selling fake parts. |
| 18 | Gull | Gale Warning | solo | HD-01-SRVT / XXA-S0 / AN-K1 / LN-501 / GBG-10000 / QX-AF / B-T001 / WM-S40/1 / WM-S40/1 / LS-2001 / WG-XP1000 | 82 | 44,000 | Dr. elsa wrang named a fish after him. he is flattered. |
| 19 | Sandor Peak | Undertow | solo | HD-2002 / XCA-00 / AN-201 / LB-1000-P / GBG-XR / TRYX-BOXER / B-T001 / WC-LN350 / - / LS-200G / WG-RF/5 | 81 | 40,000 | Apprenticed to old brine (barnacle) in the deep league. |
| 20 | Rosa Fletcher | Kingfisher | solo | HD-4004 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-XW11 | 80 | 36,000 | Beat kite (solar flare) for the speed record by one hundredth. |
| 21 | Tobias Wren | Sea Glass | solo | HD-HELM / XCL-01 / AN-K1 / LN-SSVT / GBG-10000 / QX-9009 / B-T001 / WC-XP4000 / - / LS-2001 / WG-XP2000 | 79 | 32,000 | Painted sea glass from shards isolde ray brought him. |

#### Class D: Neon Wolves (Night City)

Night city. towers, neon and dark streets. these acs hunt from rooftops, use radar to see round corners and strike from the blind side of a block.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 22 | Kaito Renji | Akainu | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WM-S60/4 / RXA-77 / LS-1000W / WG-RF35 | 78 | 30,000 | Brother of suzu. quietly engaged to leila rahal of the mirage cartel. |
| 23 | Suzu Renji | Shiroinu | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WC-LN350 / RXA-77 / LS-1000W / WG-RF/5 | 77 | 27,000 | Sister of kaito. does not approve of leila rahal. |
| 24 | Jax Morrow | Bloodhound | Neon Wolves | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WR-M50 / RXA-77 / LS-200G / WG-MG500 | 75 | 24,000 | The newest wolf. owes orbital debt for his frame. |
| 25 | Madame Okonkwo | Proxy Vote | solo | HD-06-RADAR / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / COMDEX-G8 / B-P320 / WM-MVG802 / WM-MVG404 / LS-2001 / WG-HG512 | 74 | 22,000 | Funds the night shift police that deacon holt flies for. |
| 26 | Pip Lowe | Alley Cat | solo | HD-4004 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-HG770 | 73 | 20,000 | Owes the neon wolves and orbital debt. dune of the mirage cartel owes pip. |
| 27 | Deacon Holt | Streetlight | solo | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WC-CN35 / WC-CN35 / LS-3303 / WG-MG500 | 72 | 18,000 | Cousin of marshal cora dean. his partner is maxine ortega's brother. |
| 28 | Lumen | After Hours | solo | HD-D-9066 / XXA-S0 / AN-K1 / LN-501 / GBG-10000 / RATOR / B-T001 / WC-01QL / RXA-77 / LS-2001 / WG-XP1000 | 71 | 16,000 | Wants ludo fabre's circus on the show. thinks lantern jack is a stunt. |

#### Class E: Permafrost Battery (Snow Bunkers)

Snow bunkers. frozen trenches and concrete bunkers. these acs dig in, hide behind the walls and shell you with heavy guns, grenades and artillery.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 29 | Gen. Arkady Volk | Winter Line | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-GN230 / WM-L201 / - / WG-B2120 | 70 | 15,000 | Served under the colonel (last post) in the desert war. father of nadia. |
| 30 | Sgt. Nadia Volk | Hoarfrost | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WR-L24 / WM-S60/6 / - / WG-RFM118 | 68 | 13,500 | Arkady's daughter and heir to the battery. |
| 31 | Pvt. Emil Dorn | Ice Pick | Permafrost Battery | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-CN35 / WC-CN35 / - / WG-MG500 | 66 | 12,000 | The battery's youngest. mother hubbard feeds him twice. |
| 32 | Mother Hubbard | Larder | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-MOS4545 / GBX-XL / TRYX-QUAD / - / WM-X10 / WC-GN230 / - / WG-PB26 | 64 | 11,000 | Feeds the permafrost battery. they leave her alone in return. |
| 33 | Ulf Bjorn | Avalanche | solo | HD-G780 / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WR-L24 / WR-L24 / LS-3303 / WG-B2120 | 62 | 10,000 | The corporation behind his avalanche hired proctor as its safety officer. |
| 34 | Yeva Strom | Whiteout | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WC-SPGUN / - / LS-200G / WG-RF/5 | 60 | 9,000 | The battery think she is a ghost. lantern jack thinks so too. |
| 35 | Old Gruber | Dugout | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-UKI60 / GBX-TL / QX-9009 / - / WC-XC8000 / - / - / WG-RFM118 | 58 | 8,000 | Taught arkady volk, or says he did. the colonel says otherwise. |

#### Class F: Kestrel Wing (Scaffold Yard)

Scaffold yard. a building site of steel frames and platforms. these acs jump, perch and drop: the high ground wins here, and they always know where it is.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 36 | Wren Ashford | Kestrel One | Kestrel Wing | HD-ONE / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WM-S60/4 / - / LS-1000W / WG-RF35 | 56 | 7,500 | Wife of cole ashford. signed sparrow's licence. |
| 37 | Cole Ashford | Kestrel Two | Kestrel Wing | HD-ONE / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-T2 / WR-M50 / - / LS-1000W / WG-MG500 | 54 | 7,000 | Husband of wren ashford. no relation to canary of the tunnel rats. |
| 38 | Rivet | Hard Hat | solo | HD-H10 / XCH-01 / AN-3001 / LN-S3 / GBG-10000 / QX-9009 / B-P320 / WM-S60/6 / WR-S50 / LS-3303 / WG-RFM118 | 52 | 6,500 | Wants the kestrels off his scaffold. has filed nineteen complaints. |
| 39 | Amira Desai | Crane Dancer | solo | HD-4004 / XXA-S0 / AN-25 / LN-501 / GBG-10000 / QX-AF / B-HP25 / WM-S40/2 / - / LS-1000W / WG-HG512 | 50 | 6,000 | Doubled for zaza fabre in a circus film. |
| 40 | The Surveyor | Plumb Line | solo | HD-08-DISH / XCA-00 / AN-K1 / LB-4400 / GBG-XR / QX-9009 / B-P350 / WC-LN350 / - / LS-2001 / WG-RF/P | 48 | 5,500 | Surveyed the yard with astrid kohl. they still disagree about one measurement. |
| 41 | Dolly Marsh | Wrecking Ball | solo | HD-G780 / XCH-01 / AN-D-7001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WM-X5-AA / WC-ST120 / LS-3303 / WG-B2120 | 46 | 5,000 | Demolished the old arena the architect built first. |
| 42 | Sparrow | First Perch | solo | HD-01-SRVT / XCA-00 / AN-201 / LB-1000-P / GBG-XR / TRYX-BOXER / B-T001 / WM-S40/1 / - / LS-2001 / WG-RF35 | 44 | 4,500 | Wren ashford signed sparrow's licence. sparrow still has the pen. |

#### Class G: Lamplight Wreckers (Dark Warehouse)

Dark warehouse. low roof, dark corners, no room to fly. every ac here fights up close with blades, flames, shotguns and raw armour. the entry class.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 43 | Magda Krupp | Furnace | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-21 / B-P320 / WC-ST120 / WC-ST120 / LS-3303 / WG-FG99 | 42 | 4,000 | Learned to fight on bea hollis's shift in the deep cavern. buys cartel parts. |
| 44 | Otto Krupp | Bellows | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-21 / B-P320 / WC-SPGUN / WM-X5-AA / LS-3303 / WG-FGI-00 | 40 | 3,600 | Magda's brother. grundy of the tunnel rats is the only man louder. |
| 45 | Tiny | Forklift | Lamplight Wreckers | HD-H10 / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-21 / - / WC-CN35 / WC-CN35 / - / WG-MG500 | 38 | 3,200 | The krupps found him asleep in a crate and kept him. |
| 46 | Nell Vance | Moth | solo | HD-4004 / XXA-S0 / AN-25 / LN-1001-PX-0 / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-HG770 | 36 | 2,800 | Sister of coral vance (reef), who is paying off her debts in the deep league. |
| 47 | Bruno Salt | Knuckles | solo | HD-GRY-NX / XCH-01 / AN-3001 / LNKS-1B46J / GBG-10000 / QX-21 / B-P320 / WC-SPGUN / - / LS-99-MOONLIGHT / WG-HG512 | 34 | 2,400 | Worked the docks with brother silas before either had an ac. |
| 48 | Patch | Stowaway | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-P350 / WC-ST120 / - / LS-200G / WG-AR1000 | 32 | 2,000 | Pen pal of rafe calloway, the silo rat. |
| 49 | Lamp | Night Watch | solo | HD-06-RADAR / XCA-00 / AN-101 / LN-1001 / GBG-XR / COMDEX-G0 / B-P320 / WM-S40/1 / RXA-77 / LS-2001 / WG-RF35 | 30 | 1,600 | The first ac every new pilot meets. has never taken a day off. |

### ACR DEEP LEAGUE

The unsanctioned league under calder city. no cameras, no safety rules, bigger purses.

#### Class A: The Prototypes (Chrome Test Lab (Pillar Hall when Phantasma isn't imported))

Chrome test lab. a sealed corporate test floor. the deep league's summit: experimental frames and the pilots who survived them.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 1 | The Architect | Keystone | solo | HD-X1487 / XCH-01 / AN-K1 / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / XCS-9900 / - / LS-99-MOONLIGHT / WG-1-KARASAWA | 100 +HP9 | 750,000 | Taught solace to fly. solace left the deep league to get away from him. |
| 2 | Dr. Iris Kalderon | Lazarus-01 | Lazarus Unit | HD-REDEYE / XXA-S0 / AN-K1 / LN-2KZ-SP / GBG-10000 / RATOR / B-HP25 / WC-XP4000 / WM-S40/2 / LS-1000W / WG-XP2000 | 99 +HP7 | 620,000 | Brought subject 7 and subject 9 back. owes the architect her life and hates it. |
| 3 | Subject 7 | Lazarus-07 | Lazarus Unit | HD-REDEYE / XXA-S0 / AN-K1 / LN-2KZ-SP / GBG-10000 / RATOR / B-HP25 / WC-01QL / - / LS-99-MOONLIGHT / WG-HG770 | 98 +HP7 | 560,000 | Solace attended her funeral. halo meridian took her place in the crown. |
| 4 | Subject 9 | Lazarus-09 | Lazarus Unit | HD-REDEYE / XXA-S0 / AN-K1 / LN-2KZ-SP / GBG-10000 / RATOR / B-HP25 / WM-S60/4 / WM-S40/2 / LS-1000W / WG-XP2000 | 97 +HP6 | 520,000 | Flies cover for subject 7. dr. kalderon is the only voice he answers. |
| 5 | Maxine Ortega | Test Bed | solo | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WM-L201 / WC-CN35 / LS-3303 / WG-B2180 | 96 +HP5 | 480,000 | Her brother is deacon holt's partner on the night shift. |
| 6 | Emery Voss | Glass Cannon | solo | HD-D-9066 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / RATOR / B-HP25 / WC-IR24 / - / LS-1000W / WG-RF/P | 97 +HP5 | 440,000 | Brother of maren voss (widow's lantern). she pays his debts to the architect. |
| 7 | Proctor | Redline | solo | HD-H10 / XCH-01 / AN-863-B / LN-3001C / GBG-10000 / QX-9009 / B-VR-33 / WX-C/4 / - / LS-3303 / WG-XC4 | 95 +HP4 | 400,000 | Signs off every lazarus launch. has ordered subject 7 shut down twice. |

#### Class B: Mirage Cartel (Sundown Desert (Red Dusk Town when Phantasma isn't imported))

Sundown desert. open dunes, heat shimmer and long sightlines. these acs stay fast and far away, and shoot from where the sun is behind them.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 8 | Qasim Rahal | Sirocco | Mirage Cartel | HD-ZERO / XCA-00 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WC-LN350 / WM-S60/4 / LS-1000W / WG-RF/P | 94 +HP3 | 380,000 | Brother of leila rahal. sells parts to the public league through the krupps. |
| 9 | Leila Rahal | Heatstroke | Mirage Cartel | HD-ZERO / XCA-00 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/4 / WM-S60/4 / LS-1000W / WG-XP2000 | 93 +HP3 | 350,000 | Sister of qasim rahal. engaged to kaito renji of the neon wolves, quietly. |
| 10 | Dune | Sandglass | Mirage Cartel | HD-ZERO / XCA-00 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WR-S50 / WM-S40/2 / LS-200G / WG-RF35 | 92 +HP2 | 320,000 | Grew up with the rahals. pip lowe owes dune a favour. |
| 11 | Vulture | Carrion | solo | HD-08-DISH / XCA-00 / AN-201 / LB-H230 / GBG-XR / QX-9009 / B-T2 / WC-ST120 / WM-MVG404 / LS-200G / WG-RF/5 | 91 +HP2 | 290,000 | The cartel has a price on her head. old brine buys what she salvages. |
| 12 | Juno Pike | Oasis | solo | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-LN350 / WM-L201 / - / WG-RFM118 | 90 +HP1 | 260,000 | The mirage cartel's only supplier they cannot threaten. |
| 13 | The Colonel | Last Post | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-MOS4545 / GBX-XL / TRYX-QUAD / - / WC-GN230 / WM-S60/6 / - / WG-B2120 | 89 +HP1 | 230,000 | Gen. arkady volk served under him. they still write. |
| 14 | Kite | Solar Flare | solo | HD-01-SRVT / XXA-S0 / AN-25 / LN-SSVT / GBG-10000 / QX-AF / B-T001 / WC-XP4000 / - / LS-1000W / WG-XP1000 | 88 | 200,000 | Raced rosa fletcher for the speed record and lost by a hundredth. wants a rematch. |

#### Class C: Tunnel Rats (Dark Cavern (Dark Warehouse when Phantasma isn't imported))

Dark cavern. low rock, no light and tight turns. a miners' union owns these fights: radar, flame, mines and blades, all up close.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 15 | Bea Hollis | Deep Shift | Tunnel Rats | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WC-SPGUN / RXA-77 / LS-99-MOONLIGHT / WG-FG99 | 88 | 190,000 | Magda krupp learned the trade on bea's shift. neither will say what happened. |
| 16 | Wren Mole | Canary | Tunnel Rats | HD-06-RADAR / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WC-CN35 / RZT-333 / LS-3303 / WG-MG500 | 86 | 170,000 | No relation to wren ashford, which both of them are tired of explaining. |
| 17 | Grundy | Cave-In | Tunnel Rats | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WRR-10 / WM-X5-AA / LS-3303 / WG-PB26 | 85 | 150,000 | Otto krupp calls him the only man louder than himself. |
| 18 | Lantern Jack | Will-O-Wisp | solo | HD-4004 / XXA-S0 / AN-25 / LN-1001B / GBG-10000 / QX-AF / B-HP25 / P77-ST / - / LS-1000W / WG-HG770 | 84 | 140,000 | The rats swear he was a miner lost in '79. lumen thinks he is a publicity stunt. |
| 19 | Astrid Kohl | Stalactite | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / QX-9009 / B-T2 / WC-LN350 / - / LS-200G / WG-RF/5 | 83 | 130,000 | Surveyed the scaffold yard with the surveyor. they still disagree about one measurement. |
| 20 | Hank Doyle | Mother Lode | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-CN35 / WC-GN230 / - / WG-MG500 | 82 | 120,000 | The tunnel rats have been striking against him for six years. |
| 21 | Echo | Sonar | solo | HD-06-RADAR / XCA-00 / AN-K1 / LN-1001B / GBG-XR / TRYX-QUAD / B-P350 / RZ-Fw2 / WM-S40/1 / LS-1000W / WG-RF35 | 81 | 110,000 | Grundy set the charge that blinded him. echo forgave him. grundy has not forgiven himself. |

#### Class D: Sundown Posse (Red Dusk Town)

Red dusk town. low houses, one main street, the sun on the horizon. duels at dusk: hand guns, rifles and quick legs, and cover behind every wall.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 22 | Marshal Cora Dean | Tin Star | solo | HD-ONE / XCA-00 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WR-M50 / WM-S40/2 / LS-1000W / WG-HG770 | 82 | 105,000 | Has a warrant for every member of the nolan gang. deacon holt is her cousin. |
| 23 | Bart Nolan | Outlaw | Nolan Gang | HD-2002 / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WM-S60/4 / WR-S50 / LS-200G / WG-HG512 | 81 | 98,000 | Father of billy, brother of ruby. the mirage cartel wants him alive, for now. |
| 24 | Billy Nolan | Young Gun | Nolan Gang | HD-2002 / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WR-S50 / WR-S50 / LS-1000W / WG-HG770 | 80 | 92,000 | Idolises solace. has never been to the moon. |
| 25 | Ruby Nolan | Rattler | Nolan Gang | HD-2002 / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WM-S40/2 / - / LS-200G / WG-MG500/E | 79 | 86,000 | Deals with leila rahal behind bart's back. |
| 26 | Padre Tomas | Last Rites | solo | HD-X1487 / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WC-GN230 / - / LS-3303 / WG-RF35 | 78 | 80,000 | Trained abbess corvina. the pillar saints still use his paint. |
| 27 | Doc Halloran | Snake Oil | solo | HD-12-RADAR / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-QUAD / B-P350 / WM-S60/6 / WM-MVG404 / LS-2001 / WG-HG235 | 76 | 74,000 | Meri kalani threw him off the ocean platform for selling fake parts. |
| 28 | The Stranger | No Name | solo | HD-HELM / XCA-00 / AN-K1 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WC-LN350 / - / LS-1000W / WG-RF/P | 75 | 68,000 | The marshal thinks he is a bounty hunter. bart nolan thinks he is here for bart. |

#### Class E: House Varga (Garden Plaza)

Garden plaza. hedges, fountains and open lawns between the cover. an old family's private grounds: elegant duellists and missiles over the hedgerows.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 29 | Countess Varga | Orchid | House Varga | HD-X1487 / XCL-01 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/4 / - / LS-99-MOONLIGHT / WG-XP2000 | 74 | 64,000 | Mother of mattias. her late husband funded the architect's first arena. |
| 30 | Lord Mattias Varga | Topiary | House Varga | HD-X1487 / XCL-01 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WM-S40/2 / LS-1000W / WG-RF35 | 72 | 58,000 | Has applied to join the pillar saints three times. the countess tore up all three. |
| 31 | Sebastian | Valet | House Varga | HD-X1487 / XCL-01 / AN-K1 / LN-1001B / GBG-10000 / QX-9009 / B-VR-33 / WC-CN35 / - / LS-3303 / WG-HG512 | 71 | 52,000 | Served beaufort kessler's father first. left on a matter of honour. |
| 32 | Rosalind Faire | Thorn | solo | HD-4004 / XXA-S0 / AN-25 / LN-2KZ-SP / GBG-10000 / QX-AF / B-HP25 / WR-S50 / - / LS-1000W / WG-HG770 | 70 | 47,000 | Secretly on baron kessler's payroll. the countess knows, and keeps her anyway. |
| 33 | Baron Kessler | Peacock | solo | HD-ZERO / XCH-01 / AN-863-B / LNKS-1B46J / GBG-10000 / QX-9009 / B-VR-33 / WM-S60/6 / WM-S60/4 / LS-200G / WG-RF35 | 69 | 42,000 | Sworn enemy of house varga. pays rosalind faire. lost his butler to them. |
| 34 | Miss Primrose | Beekeeper | solo | HD-12-RADAR / XCA-00 / AN-201 / LN-S3 / GBG-XR / TRYX-QUAD / B-P350 / WM-TO100 / WM-TO100 / LS-2001 / WG-HG235 | 68 | 38,000 | Her honey is the only thing house varga and baron kessler both buy. |
| 35 | Willis | Mower | solo | HD-H10 / XCH-01 / AN-D-7001 / LC-UKI60 / GBX-XL / QX-9009 / - / WC-CN35 / WC-CN35 / - / WG-MG500 | 66 | 34,000 | The first ac most deep league rookies lose to in the garden. he keeps a tally on the shed. |

#### Class F: The Carousel (Green Silo)

Green silo. a round steel silo with one long wall that never ends. a travelling circus that fights in circles: circle-strafers, flyers and showmen.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 36 | Ludo Fabre | Big Top | The Carousel | HD-ZERO / XCA-00 / AN-201 / LN-S3 / GBG-XR / QX-9009 / B-T2 / WC-CN35 / WM-S60/4 / LS-1000W / WG-MG500 | 66 | 32,000 | Husband of zaza. lumen has offered him a show. he wants top billing. |
| 37 | Zaza Fabre | Trapeze | The Carousel | HD-ZERO / XCA-00 / AN-201 / LN-S3 / GBG-XR / QX-9009 / B-T2 / WM-S40/2 / WM-S40/2 / LS-1000W / WG-XP1000 | 65 | 30,000 | Wife of ludo. raced kite once, for fun, and beat her. |
| 38 | Oskar The Strong | Strongman | The Carousel | HD-ZERO / XCH-01 / AN-3001 / LN-3001C / GBG-10000 / QX-9009 / B-P351 / WR-L24 / WC-ST120 / LS-3303 / WG-B2120 | 64 | 28,000 | Arm-wrestled colonnade's pilot for the centre of pillar hall. it was a draw. |
| 39 | Pierrot | Sad Clown | The Carousel | HD-ZERO / XCA-00 / AN-201 / LN-S3 / GBG-XR / QX-9009 / B-T2 / WR-S50 / - / LS-99-MOONLIGHT / WG-HG235 | 62 | 26,000 | Painted differently from the troupe by his own wish. zaza does not know why. |
| 40 | Ines Fuego | Fire Eater | The Carousel | HD-ZERO / XCA-00 / AN-201 / LN-S3 / GBG-XR / QX-9009 / B-T2 / WM-X15-EX / - / LS-200G / WG-FG99 | 61 | 24,000 | Furnace's pilot magda krupp has tried to hire her four times. |
| 41 | Rafe Calloway | Silo Rat | solo | HD-2002 / XCA-00 / AN-201 / LB-4401 / GBG-XR / TRYX-BOXER / B-P350 / WC-ST120 / WM-S40/1 / LS-200G / WG-RF35 | 60 | 22,000 | Marta green's grandson. patch from the warehouse is his pen pal. |
| 42 | Marta Green | Harvest | solo | HD-H10 / XCH-01 / AN-3001 / LN-S3 / GBG-10000 / QX-21 / B-P320 / WM-S40/2 / - / LS-2001 / WG-RFM118 | 59 | 20,000 | Rafe calloway's grandmother. the architect has offered to buy her out nine times. |

#### Class G: Drowned Choir (Seabed)

Seabed. a sunken floor where boosters drag and sound carries. the deep league's entry class: heavy, steady acs that hug the floor and fire rockets through the murk.

| Rank | Pilot | AC | Team | Build (head / core / arms / legs / gen / FCS / booster / back L / back R / blade / hand) | Skill | Prize | Ties |
|---|---|---|---|---|---|---|---|
| 43 | Cantor Abel | Deep Hymn | Drowned Choir | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WR-M70 / WR-M70 / LS-3303 / WG-B2120 | 58 | 18,000 | Sang at isolde ray's wedding. halcyon tide and the choir share a harbour. |
| 44 | Novice Mira | Undersong | Drowned Choir | HD-GRY-NX / XCH-01 / AN-3001 / LN-3001C / GBX-XL / QX-9009 / B-P351 / WM-S60/4 / WR-S50 / LS-3303 / WG-RF35 | 56 | 16,000 | Odell ray writes to her. she has not written back yet. |
| 45 | Brother Silas | Leviathan | Drowned Choir | HD-GRY-NX / XCH-01 / AN-3001 / LC-MOS18 / GBX-XL / QX-9009 / - / WC-GN230 / WR-L24 / - / WG-MG500 | 55 | 14,000 | Was a docker with bruno salt before either of them had an ac. |
| 46 | Old Brine | Barnacle | solo | HD-H10 / XCH-01 / AN-D-7001 / LN-3001C / GBG-10000 / QX-21 / B-P320 / WC-SPGUN / WM-X10 / LS-3303 / WG-FGI-00 | 54 | 12,000 | Sandor peak (undertow) was his apprentice. buys everything vulture salvages. |
| 47 | Coral Vance | Reef | solo | HD-2002 / XCA-00 / AN-201 / LN-1001B / GBG-XR / QX-9009 / B-T2 / WR-S50 / WM-S40/1 / LS-1000W / WG-RF35 | 52 | 10,000 | Sister of nell vance (moth). the wreckers still hold nell's marker. |
| 48 | Dr. Elsa Wrang | Pressure | solo | HD-08-DISH / XCA-00 / AN-K1 / LB-4401 / GBG-XR / QX-9009 / B-P350 / WC-LN350 / - / LS-2001 / WG-RF/5 | 51 | 8,500 | Surveyed the reef with coral vance. one of the fish is named after gull. |
| 49 | Finn Marlowe | Shipwreck | solo | HD-01-SRVT / XCA-00 / AN-101 / LN-1001 / GBG-XR / COMDEX-G0 / B-P320 / WR-S50 / - / LS-2001 / WG-RF35 | 50 | 7,000 | Isolde ray fired him. odell ray still buys him dinner. |


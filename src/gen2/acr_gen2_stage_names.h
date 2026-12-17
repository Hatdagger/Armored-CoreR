/* [Gen2] Armored Core 2's own names for its arena and VS stages (2026-12-17).
 *
 * SLUS_200.14's battlefield list: names at 0x427B00 (pointers, 13 named, then
 * CAVE) and the map each pick loads at 0x427B50 (u32 70, 71, ...: AC2DATA file
 * 100 + map, so files 170-183). Files 150-157, the arena's own eight, are the
 * same places as 176-183 (177 is 151 face for face; gen2-stages.md), which the
 * stages' textures agree with: 151 carries "ECV-27" (the carrier), 153 is the
 * bare dome, 154 a base with a helipad, 155 water, grass and gates, 156 city
 * fronts by a road, 157 rock only. Names as the disc spells them ("CARIER"),
 * underscores as spaces. Plain C, header only: the importer and the game. */
#ifndef ACR_GEN2_STAGE_NAMES_H
#define ACR_GEN2_STAGE_NAMES_H

static const char *const acr_gen2_vs_stage_names[14] = {
    "OLD DOME OF MURAKUMO", "MALEA BASE", "LAVA ZONE", "ARDEN RIVER", "ZIO MATRIX'S MARS HQ", "FALNA CRATERS",
    "ORBITAL RING", "EMERAUDE CARIER", "ABYSS", "BATTLE DOME", "ETAL BASE", "SLUICE GATE", "ABANDONED HIGHWAY", "CAVE",
};

/* AC2DATA file `file` (150-157, 170-183) -> its name, or NULL. */
static inline const char *acr_gen2_stage_name(unsigned file) {
    if (file >= 170 && file < 184) return acr_gen2_vs_stage_names[file - 170];
    if (file >= 150 && file < 158) return acr_gen2_vs_stage_names[file - 150 + 6];
    return 0;
}

#endif
